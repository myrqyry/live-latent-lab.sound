#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstring>
#include <limits>
#include <type_traits>
#include <vector>
#include <stdexcept>

namespace starter::runtime {
// Power-of-two storage indexing survives unsigned
// cursor wrap. Producer owns head, consumer owns tail. No producer eviction.
// T must be an owned value (not a borrowed OBS buffer). Both lanes must stop
// before reset/destruction. Construct large queues outside real-time paths.
namespace detail {
template<class T, class Storage, bool ReservedSlot> class SpscStorage {
	static_assert(std::is_trivially_copyable_v<T> && std::is_nothrow_default_constructible_v<T>);
	static_assert(std::atomic<std::size_t>::is_always_lock_free);
	Storage storage_{};
	alignas(64) std::atomic<std::size_t> head_{0};
	alignas(64) std::atomic<std::size_t> tail_{0};

	void copy_in(std::size_t head, const T *input, std::size_t n) noexcept
	{
		const auto offset = head & (storage_.size() - 1);
		const auto first = std::min(n, storage_.size() - offset);
		std::memcpy(storage_.data() + offset, input, first * sizeof(T));
		if (first < n)
			std::memcpy(storage_.data(), input + first, (n - first) * sizeof(T));
		head_.store(head + n, std::memory_order_release);
	}

protected:
	SpscStorage() = default;
	explicit SpscStorage(std::size_t size) : storage_(size) {}

public:
	std::size_t capacity() const noexcept { return storage_.size() - (ReservedSlot ? 1 : 0); }

	// Snapshot only, not a reservation. Clamp inconsistent observations
	// from a third (diagnostic) lane; producer/consumer use their own cursor.
	std::size_t available() const noexcept
	{
		const auto head = head_.load(std::memory_order_acquire);
		const auto tail = tail_.load(std::memory_order_acquire);
		const auto count = head - tail;
		return count <= capacity() ? count : 0;
	}

	// Producer only. Partial writes retain accepted prefix; caller sees loss.
	std::size_t write(const T *input, std::size_t n) noexcept
	{
		if (!input || !n)
			return 0;
		const auto head = head_.load(std::memory_order_relaxed);
		const auto tail = tail_.load(std::memory_order_acquire);
		const auto count = std::min(n, capacity() - (head - tail));
		if (count)
			copy_in(head, input, count);
		return count;
	}

	// Producer only. Use for whole audio blocks or indivisible packets.
	bool write_exact(const T *input, std::size_t n) noexcept
	{
		if (!input || !n || n > capacity())
			return false;
		const auto head = head_.load(std::memory_order_relaxed);
		const auto tail = tail_.load(std::memory_order_acquire);
		if (head - tail > capacity() - n)
			return false;
		copy_in(head, input, n);
		return true;
	}

	// Consumer only. Copies before releasing slots back to the producer.
	std::size_t read(T *output, std::size_t n) noexcept
	{
		if (!output || !n)
			return 0;
		const auto tail = tail_.load(std::memory_order_relaxed);
		const auto head = head_.load(std::memory_order_acquire);
		const auto count = std::min(n, head - tail);
		if (!count)
			return 0;
		const auto offset = tail & (storage_.size() - 1);
		const auto first = std::min(count, storage_.size() - offset);
		std::memcpy(output, storage_.data() + offset, first * sizeof(T));
		if (first < count)
			std::memcpy(output + first, storage_.data(), (count - first) * sizeof(T));
		tail_.store(tail + count, std::memory_order_release);
		return count;
	}

	// Consumer-only explicit discard of the observed unread prefix.
	std::size_t discard_available() noexcept
	{
		const auto tail = tail_.load(std::memory_order_relaxed);
		const auto head = head_.load(std::memory_order_acquire);
		tail_.store(head, std::memory_order_release);
		return head - tail;
	}

	void reset_stopped() noexcept
	{
		head_.store(0, std::memory_order_relaxed);
		tail_.store(0, std::memory_order_relaxed);
	}
};
} // namespace detail

// Exactly Capacity usable elements, stored inline.
template<class T, std::size_t Capacity> class SpscRing : public detail::SpscStorage<T, std::array<T, Capacity>, false> {
	static_assert(Capacity && !(Capacity & (Capacity - 1)), "Capacity must be a power of two");
	static_assert(Capacity <= std::numeric_limits<std::size_t>::max() / 2);

public:
	static constexpr std::size_t capacity() noexcept { return Capacity; }
};

// Runtime-sized sample storage. Preserve the existing Sound contract:
// next power-of-two storage, one reserved slot, minimum usable capacity 1.
// Allocation occurs only on construction, never in a queue operation.
template<class T> class DynamicSpscRing : public detail::SpscStorage<T, std::vector<T>, true> {
	using Base = detail::SpscStorage<T, std::vector<T>, true>;
	static std::size_t storage_size(std::size_t requested)
	{
		constexpr auto max = std::numeric_limits<std::size_t>::max() / 2 + 1;
		requested = std::max(requested, std::size_t(1));
		if (requested >= max)
			throw std::length_error("ring buffer capacity overflow");
		std::size_t size = 2;
		while (size <= requested)
			size *= 2;
		return size;
	}

public:
	explicit DynamicSpscRing(std::size_t requested) : Base(storage_size(requested)) {}
};
} // namespace starter::runtime
