// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <poll.h>
#include <sys/socket.h>

namespace sound_transport {
using TransportClock = std::chrono::steady_clock;
enum class TransferCode { ok, deadline, cancelled, pipeline_failed, peer_closed, io_error };
struct TransferResult { TransferCode code; size_t bytes; int error = 0; };

inline const char* transfer_name(TransferCode c) {
    switch (c) {
    case TransferCode::ok: return "ok";
    case TransferCode::deadline: return "deadline";
    case TransferCode::cancelled: return "cancelled";
    case TransferCode::pipeline_failed: return "pipeline_failed";
    case TransferCode::peer_closed: return "peer_closed";
    case TransferCode::io_error: return "io_error";
    }
    return "unknown";
}

template <class Cancel>
TransferResult transfer_exact(int fd, void* ptr, size_t n, bool write,
                              TransportClock::time_point deadline, Cancel&& cancel) {
    auto* p = static_cast<char*>(ptr);
    size_t done = 0;
    if (fd < 0) return {TransferCode::io_error, 0, EBADF};
    while (done < n) {
        const auto why = cancel();
        if (why != TransferCode::ok) return {why, done};
        const auto now = TransportClock::now();
        if (now >= deadline) return {TransferCode::deadline, done};
        const auto remaining = std::chrono::ceil<std::chrono::milliseconds>(deadline - now).count();
        pollfd e{fd, short(write ? POLLOUT : POLLIN), 0};
        int z = ::poll(&e, 1, int(std::min<int64_t>(10, remaining)));
        if (z < 0 && errno == EINTR) continue;
        if (z < 0) return {TransferCode::io_error, done, errno};
        if (!z) continue;
        if (e.revents & POLLNVAL) return {TransferCode::io_error, done, EBADF};
        if (!(e.revents & (write ? POLLOUT : POLLIN))) {
            if (e.revents & POLLHUP) return {TransferCode::peer_closed, done};
            if (e.revents & POLLERR) {
                int err = 0;
                socklen_t len = sizeof(err);
                if (::getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &len)) err = errno;
                return {err == EPIPE || err == ECONNRESET ? TransferCode::peer_closed : TransferCode::io_error, done, err};
            }
            continue;
        }
        const auto after = cancel();
        if (after != TransferCode::ok) return {after, done};
        if (TransportClock::now() >= deadline) return {TransferCode::deadline, done};
        const auto m = write ? ::send(fd, p + done, n - done, MSG_NOSIGNAL | MSG_DONTWAIT)
                             : ::recv(fd, p + done, n - done, MSG_DONTWAIT);
        if (m < 0 && (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK)) continue;
        if (m < 0) return {errno == EPIPE || errno == ECONNRESET ? TransferCode::peer_closed : TransferCode::io_error, done, errno};
        if (!m) return {TransferCode::peer_closed, done};
        done += size_t(m);
    }
    return {TransferCode::ok, done};
}
} // namespace sound_transport
