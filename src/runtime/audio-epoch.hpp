// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <atomic>
#include <cstdint>

namespace starter::runtime {
// Odd generations admit capture, nonzero even generations are paused;
// zero permanently disables the configured pipeline. One audio lane and
// one worker lane acknowledge only after they finish their old-generation
// publication. Callers own queue discards, model reset and final validation.
class AudioEpoch {
	static_assert(std::atomic<uint64_t>::is_always_lock_free);
	std::atomic<uint64_t> state_, audio_ack_, worker_ack_;

public:
	explicit AudioEpoch(uint64_t initial, uint64_t audio_ack = 0, uint64_t worker_ack = 0) noexcept
		: state_(initial),
		  audio_ack_(audio_ack),
		  worker_ack_(worker_ack)
	{
	}
	uint64_t epoch() const noexcept { return state_.load(std::memory_order_acquire); }
	bool current(uint64_t e) const noexcept { return (e & 1) && epoch() == e; }
	void fault(uint64_t e) noexcept
	{
		if (e & 1)
			state_.compare_exchange_strong(e, e + 1, std::memory_order_acq_rel, std::memory_order_acquire);
	}
	// Serialized worker/control transition; zero is never restarted.
	uint64_t restart() noexcept
	{
		auto e = epoch();
		if (!e || (e & 1))
			return 0;
		return state_.compare_exchange_strong(e, e + 1, std::memory_order_acq_rel, std::memory_order_acquire)
			       ? e + 1
			       : 0;
	}
	// Audio lane only: no old input may be written after this acknowledgement.
	void ack_audio(uint64_t e) noexcept
	{
		if (audio_ack_.load(std::memory_order_relaxed) != e)
			audio_ack_.store(e, std::memory_order_release);
	}
	// Worker lane only: old output publication and input discard must finish first.
	void ack_worker(uint64_t e) noexcept { worker_ack_.store(e, std::memory_order_release); }
	bool audio_acknowledged(uint64_t e) const noexcept { return audio_ack_.load(std::memory_order_acquire) == e; }
	bool worker_acknowledged(uint64_t e) const noexcept { return worker_ack_.load(std::memory_order_acquire) == e; }
};
} // namespace starter::runtime
