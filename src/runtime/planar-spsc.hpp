// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <type_traits>
#include <vector>

namespace starter::runtime {
// Construction-allocated planar storage, exactly capacity frames per plane.
// All planes share a publication cursor. Each lane is serialized, and owns
// its cursor; no allocations or waits during push/pop/visit/discard.
// Cursors run modulo 2*capacity, so arbitrary (not just power-of-two)
// capacities retain physical indexing across counter wrap.
template<class T> class PlanarSpsc {
	static_assert(std::is_trivially_copyable_v<T> && std::is_nothrow_default_constructible_v<T>);
	static_assert(std::atomic<size_t>::is_always_lock_free);
	const size_t capacity_, channels_;
	std::vector<T> storage_;
	alignas(64) std::atomic<size_t> head_{0};
	alignas(64) std::atomic<size_t> tail_{0};

	static size_t storage_size(size_t capacity, size_t channels)
	{
		if (!capacity || !channels)
			throw std::invalid_argument("planar queue needs nonzero capacity and channels");
		if (capacity > std::numeric_limits<size_t>::max() / 2 ||
		    capacity > std::numeric_limits<size_t>::max() / channels)
			throw std::length_error("planar queue capacity overflow");
		return capacity * channels;
	}
	size_t distance(size_t head, size_t tail) const noexcept
	{
		return head >= tail ? head - tail : capacity_ * 2 - tail + head;
	}
	size_t advance(size_t cursor, size_t n) const noexcept
	{
		const auto remaining = capacity_ * 2 - cursor;
		return n < remaining ? cursor + n : n - remaining;
	}

public:
	PlanarSpsc(size_t capacity, size_t channels)
		: capacity_(capacity),
		  channels_(channels),
		  storage_(storage_size(capacity, channels))
	{
	}
	size_t capacity() const noexcept { return capacity_; }
	size_t channels() const noexcept { return channels_; }
	size_t available() const noexcept
	{
		const auto head = head_.load(std::memory_order_acquire);
		const auto tail = tail_.load(std::memory_order_acquire);
		const auto n = distance(head, tail);
		return n <= capacity_ ? n : 0;
	}
	// Source supplies one contiguous plane for the requested frame count.
	// Validate every plane before publishing any; null is not silence.
	bool push(const T *const *planes, size_t frames) noexcept
	{
		if (!planes || !frames || frames > capacity_)
			return false;
		const auto head = head_.load(std::memory_order_relaxed);
		const auto tail = tail_.load(std::memory_order_acquire);
		if (distance(head, tail) > capacity_ - frames)
			return false;
		for (size_t ch = 0; ch < channels_; ++ch)
			if (!planes[ch])
				return false;
		const auto offset = head % capacity_;
		const auto first = std::min(frames, capacity_ - offset);
		for (size_t ch = 0; ch < channels_; ++ch) {
			auto *dst = storage_.data() + ch * capacity_;
			std::memcpy(dst + offset, planes[ch], first * sizeof(T));
			if (first < frames)
				std::memcpy(dst, planes[ch] + first, (frames - first) * sizeof(T));
		}
		head_.store(advance(head, frames), std::memory_order_release);
		return true;
	}
	// The visitor receives base of planar storage, stride, first offset and
	// first-span size. The second span starts at zero. All requested frames
	// remain leased until the synchronous noexcept visitor returns.
	template<class Visit> bool consume(size_t frames, Visit &&visit) noexcept
	{
		static_assert(std::is_nothrow_invocable_v<Visit &, const T *, size_t, size_t, size_t>);
		if (!frames || frames > capacity_)
			return false;
		const auto tail = tail_.load(std::memory_order_relaxed);
		const auto head = head_.load(std::memory_order_acquire);
		if (distance(head, tail) < frames)
			return false;
		const auto offset = tail % capacity_;
		const auto first = std::min(frames, capacity_ - offset);
		visit(static_cast<const T *>(storage_.data()), capacity_, offset, first);
		tail_.store(advance(tail, frames), std::memory_order_release);
		return true;
	}
	bool pop(T *const *planes, size_t frames) noexcept
	{
		if (!planes || !frames || frames > capacity_)
			return false;
		for (size_t ch = 0; ch < channels_; ++ch)
			if (!planes[ch])
				return false;
		return consume(frames, [&](const T *base, size_t stride, size_t offset, size_t first) noexcept {
			for (size_t ch = 0; ch < channels_; ++ch) {
				const auto *src = base + ch * stride;
				std::memcpy(planes[ch], src + offset, first * sizeof(T));
				if (first < frames)
					std::memcpy(planes[ch] + first, src, (frames - first) * sizeof(T));
			}
		});
	}
	size_t discard_available() noexcept
	{
		const auto tail = tail_.load(std::memory_order_relaxed);
		const auto head = head_.load(std::memory_order_acquire);
		tail_.store(head, std::memory_order_release);
		return distance(head, tail);
	}
};
} // namespace starter::runtime
