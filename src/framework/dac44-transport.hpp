#pragma once
#include "dac44_live_protocol.hpp"
#include "worker_transport.hpp"

namespace sound_dac44 {
using sound_transport::TransportClock;
using sound_transport::TransferCode;
using sound_transport::TransferResult;
using sound_transport::transfer_name;
using sound_transport::transfer_exact;

inline const char* reply_error(const Reply& r, uint32_t seq) {
    if (r.magic != magic) return "reply_magic";
    if (r.sequence != seq) return "reply_sequence";
    if (r.status) return "reply_status";
    if (r.frames != live_window) return "reply_frames";
    return nullptr;
}
} // namespace sound_dac44
