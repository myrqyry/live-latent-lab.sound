// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <array>
#include <atomic>
#include <memory>

namespace starter::runtime {
enum class NullPublication { ignore, clear };

// Latest-wins owning mailbox, using the same slot exchange protocol as
// LatestMailbox. One serialized publisher and one serialized consumer.
// A borrowed packet remains valid until the next consume; no reference may
// survive that boundary. Only the publisher reclaims superseded or retired
// objects; consume never allocates, destroys, or waits. Stop both lanes and
// destroy on a non-real-time owner thread. GPU teardown still requires its
// appropriate context; this type does not provide one.
template<class T, NullPublication Nulls = NullPublication::ignore> class RealtimeHandoff {
	static_assert(std::atomic<unsigned>::is_always_lock_free);
	static constexpr unsigned pending = 4;
	static constexpr unsigned index_mask = 3;
	std::array<std::unique_ptr<T>, 3> slots_{};
	alignas(64) unsigned publisher_ = 0;
	alignas(64) unsigned consumer_ = 2;
	alignas(64) std::atomic<unsigned> exchange_{1};

public:
	RealtimeHandoff() = default;
	RealtimeHandoff(const RealtimeHandoff &) = delete;
	RealtimeHandoff &operator=(const RealtimeHandoff &) = delete;

	void publish(std::unique_ptr<T> value) noexcept
	{
		if constexpr (Nulls == NullPublication::ignore) {
			if (!value)
				return;
		}
		slots_[publisher_] = std::move(value);
		const unsigned old = exchange_.exchange(publisher_ | pending, std::memory_order_acq_rel);
		publisher_ = old & index_mask;
		// This slot now belongs exclusively to the publisher, even if it
		// formerly held the consumer's active packet.
		slots_[publisher_].reset();
	}

	T *consume() noexcept
	{
		if (exchange_.load(std::memory_order_acquire) & pending) {
			const unsigned old = exchange_.exchange(consumer_, std::memory_order_acq_rel);
			consumer_ = old & index_mask;
		}
		return slots_[consumer_].get();
	}
};
} // namespace starter::runtime
