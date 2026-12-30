// windows.h defines min/max as macros, which breaks std::min / std::max.
#ifndef NOMINMAX
#  define NOMINMAX
#endif

#include "transport/server.h"

#include "codec/decoder.h"
#include "codec/encoder.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

#ifdef _WIN32
#  include <winsock2.h>
#  include <ws2tcpip.h>
#  pragma comment(lib, "ws2_32.lib")
#else
#  error "This server currently targets Winsock only."
#endif

namespace secs::hsms {
namespace {

constexpr std::uint32_t kMaxMessageBytes = 64u * 1024u * 1024u;

// select() is re-entered at least this often so stop() is not starved by a
// long timer deadline.
constexpr std::chrono::milliseconds kMaxSelectWait{200};

timeval to_timeval(std::chrono::milliseconds ms) {
    timeval tv{};
    tv.tv_sec = static_cast<long>(ms.count() / 1000);
    tv.tv_usec = static_cast<long>((ms.count() % 1000) * 1000);
    return tv;
}

bool send_all(SOCKET s, const std::uint8_t* data, std::size_t len) {
    std::size_t sent = 0;
    while (sent < len) {
        const int n = ::send(s, reinterpret_cast<const char*>(data + sent),
                             static_cast<int>(len - sent), 0);
        if (n > 0) {
            sent += static_cast<std::size_t>(n);
            continue;
        }
        if (n == SOCKET_ERROR && ::WSAGetLastError() == WSAEWOULDBLOCK) {
            fd_set writable;
            FD_ZERO(&writable);
            FD_SET(s, &writable);
            timeval tv{0, 5000}; // 5 ms
            if (::select(0, nullptr, &writable, nullptr, &tv) <= 0) return false;
            continue;
        }
        return false;
    }
    return true;
}

} // namespace

Server::Server(std::uint16_t port, const Dispatcher& dispatcher)
    : port_(port), dispatcher_(dispatcher) {
    WSADATA wsa{};
    if (::WSAStartup(MAKEWORD(2, 2), &wsa) != 0)
        throw std::runtime_error("WSAStartup failed");
    winsock_ready_ = true;

    SOCKET s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) {
        ::WSACleanup();
        winsock_ready_ = false;
        throw std::runtime_error("socket() failed");
    }

    BOOL yes = TRUE;
    ::setsockopt(s, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&yes),
                 sizeof(yes));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(port_);

    if (::bind(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == SOCKET_ERROR) {
        const int err = ::WSAGetLastError();
        ::closesocket(s);
        ::WSACleanup();
        winsock_ready_ = false;
        throw std::runtime_error("bind() failed on port " + std::to_string(port_) +
                                 " (WSA error " + std::to_string(err) + ")");
    }
    if (::listen(s, SOMAXCONN) == SOCKET_ERROR) {
        ::closesocket(s);
        ::WSACleanup();
        winsock_ready_ = false;
        throw std::runtime_error("listen() failed");
    }

    u_long nonblocking = 1;
    ::ioctlsocket(s, FIONBIO, &nonblocking);

    listen_socket_ = static_cast<ConnectionId>(s);
}

Server::~Server() {
    stop();
    if (winsock_ready_) ::WSACleanup();
}

void Server::run() {
    running_ = true;

    while (running_) {
        fd_set readable;
        FD_ZERO(&readable);
        FD_SET(static_cast<SOCKET>(listen_socket_), &readable);

        SOCKET highest = static_cast<SOCKET>(listen_socket_);
        if (client_socket_ != 0) {
            const SOCKET c = static_cast<SOCKET>(client_socket_);
            FD_SET(c, &readable);
            if (c > highest) highest = c;
        }

        auto wait = kMaxSelectWait;
        const auto until = timers_.time_until_next();
        if (until != TimerService::Clock::duration::max()) {
            const auto until_ms =
                std::chrono::duration_cast<std::chrono::milliseconds>(until);
            wait = std::min(until_ms + std::chrono::milliseconds(1), kMaxSelectWait);
            if (wait.count() < 0) wait = std::chrono::milliseconds(0);
        }

        timeval tv = to_timeval(wait);
        const int ready = ::select(0, &readable, nullptr, nullptr, &tv);

        if (ready == SOCKET_ERROR) {
            // A console interrupt (Ctrl+C, or selecting text in the window and
            // pressing Enter) aborts select() with WSAEINTR. Treat that as a
            // wake-up, not a failure -- otherwise the server exits silently and
            // looks like a crash. Any other socket error really is fatal.
            if (::WSAGetLastError() == WSAEINTR) continue;
            break;
        }
        if (ready == 0) {
            timers_.fire_expired();
            continue;
        }

        if (FD_ISSET(static_cast<SOCKET>(listen_socket_), &readable)) accept_client();

        if (client_socket_ != 0 &&
            FD_ISSET(static_cast<SOCKET>(client_socket_), &readable)) {
            read_client();
        }

        timers_.fire_expired();
    }
}

void Server::stop() {
    running_ = false;
    if (listen_socket_ != 0) {
        ::closesocket(static_cast<SOCKET>(listen_socket_));
        listen_socket_ = 0;
    }
}

void Server::accept_client() {
    SOCKET client = ::accept(static_cast<SOCKET>(listen_socket_), nullptr, nullptr);
    if (client == INVALID_SOCKET) return;

    u_long nonblocking = 1;
    ::ioctlsocket(client, FIONBIO, &nonblocking);

    // A second host can connect while the first session is still open. Drop the
    // old socket explicitly: overwriting client_socket_ would leak the handle and
    // leave the previous peer stuck in ESTABLISHED with no way to notice.
    if (client_socket_ != 0) close_client("replaced by new connection");

    client_socket_ = static_cast<ConnectionId>(client);
    rx_.clear();
    selected_ = false;
    transactions_.clear();

    std::printf("[hsms] session connected\n");
    std::fflush(stdout);

    arm_t7();
}

void Server::close_client(const char* reason) {
    if (client_socket_ == 0) return;

    std::printf("[hsms] session closed (%s)\n", reason);
    std::fflush(stdout);

    if (t7_timer_ != 0) {
        timers_.cancel(t7_timer_);
        t7_timer_ = 0;
    }

    ::closesocket(static_cast<SOCKET>(client_socket_));
    client_socket_ = 0;
    rx_.clear();
    selected_ = false;
    transactions_.clear();
}

void Server::arm_t7() {
    t7_timer_ = timers_.schedule(t7_, [this] {
        t7_timer_ = 0;
        if (!selected_) close_client("T7 not-selected timeout");
    });
}

void Server::read_client() {
    std::uint8_t buffer[4096];

    for (;;) {
        const int n = ::recv(static_cast<SOCKET>(client_socket_),
                             reinterpret_cast<char*>(buffer), sizeof(buffer), 0);
        if (n > 0) {
            rx_.insert(rx_.end(), buffer, buffer + n);
            continue;
        }
        if (n == 0) {
            close_client("peer closed");
            return;
        }
        if (::WSAGetLastError() == WSAEWOULDBLOCK) break;
        close_client("recv error");
        return;
    }

    consume_frames();
}

void Server::consume_frames() {
    for (;;) {
        if (rx_.size() < kLengthSize) return;

        const std::uint32_t len =
            (static_cast<std::uint32_t>(rx_[0]) << 24) |
            (static_cast<std::uint32_t>(rx_[1]) << 16) |
            (static_cast<std::uint32_t>(rx_[2]) << 8) |
            static_cast<std::uint32_t>(rx_[3]);

        if (len < kHeaderSize || len > kMaxMessageBytes) {
            close_client("bad frame length");
            return;
        }

        const std::size_t total = kLengthSize + len;
        if (rx_.size() < total) return;

        std::array<std::uint8_t, kHeaderSize> header_bytes{};
        std::memcpy(header_bytes.data(), rx_.data() + kLengthSize, kHeaderSize);

        const Header header = decode_header(header_bytes.data());

        std::vector<std::uint8_t> body(
            rx_.begin() + static_cast<std::ptrdiff_t>(kLengthSize + kHeaderSize),
            rx_.begin() + static_cast<std::ptrdiff_t>(total));
        rx_.erase(rx_.begin(), rx_.begin() + static_cast<std::ptrdiff_t>(total));

        on_frame(header, header_bytes, body);

        if (client_socket_ == 0) return; // the frame ended the session
    }
}

void Server::on_frame(const Header& header,
                      const std::array<std::uint8_t, kHeaderSize>& header_bytes,
                      std::span<const std::uint8_t> body) {
    switch (static_cast<SType>(header.stype)) {
    case SType::Data:
        on_data(header, header_bytes, body);
        return;

    case SType::SelectReq:
        send_control(SType::SelectRsp, header.system_bytes);
        selected_ = true;
        if (t7_timer_ != 0) {
            timers_.cancel(t7_timer_);
            t7_timer_ = 0;
        }
        std::printf("[hsms] <- Select.req, -> Select.rsp (SELECTED)\n");
        std::fflush(stdout);
        return;

    case SType::SelectRsp:
        return;

    case SType::DeselectReq:
        send_control(SType::DeselectRsp, header.system_bytes);
        selected_ = false;
        std::printf("[hsms] <- Deselect.req, -> Deselect.rsp\n");
        std::fflush(stdout);
        arm_t7();
        return;

    case SType::LinktestReq:
        send_control(SType::LinktestRsp, header.system_bytes);
        return;

    case SType::SeparateReq:
        close_client("Separate.req");
        return;

    default:
        std::printf("[hsms] unsupported SType %d, ignoring\n", header.stype);
        std::fflush(stdout);
        return;
    }
}

void Server::on_data(const Header& header,
                     const std::array<std::uint8_t, kHeaderSize>& header_bytes,
                     std::span<const std::uint8_t> body) {
    if (!selected_) {
        std::printf("[hsms] data message before Select, dropping\n");
        std::fflush(stdout);
        return;
    }

    // SEMI E37: a data message addressed to a different device id must be
    // answered with S9F1 (Unrecognized Device ID) -- session id 0xFFFF and the
    // offending header echoed back as MHEAD. Without this check a host whose
    // device id is misconfigured talks to us happily and never learns why.
    if (header.session_id != 0xFFFF && header.session_id != session_id_) {
        std::printf("[hsms] S%uF%u for unknown session id %u (expected %u) -> S9F1\n",
                    static_cast<unsigned>(header.stream),
                    static_cast<unsigned>(header.function),
                    static_cast<unsigned>(header.session_id),
                    static_cast<unsigned>(session_id_));
        std::fflush(stdout);

        Header notify;
        notify.session_id = 0xFFFF; // S9 messages use 0xFFFF per SEMI E37
        notify.wbit = false;
        notify.stream = 9;
        notify.function = 1;
        notify.ptype = 0;
        notify.stype = static_cast<std::uint8_t>(SType::Data);
        notify.system_bytes = header.system_bytes;
        send_raw(notify, std::vector<std::uint8_t>(header_bytes.begin(),
                                                   header_bytes.end()));
        return;
    }

    Message msg;
    msg.header = header;
    msg.header_bytes = header_bytes;

    try {
        msg.body = decode_item(body);
    } catch (const std::exception& e) {
        std::printf("[gem] S%dF%d body decode failed: %s -> S9F7\n", header.stream,
                    header.function, e.what());
        std::fflush(stdout);
        // S9F7 body is <ERRCODE> <MHEAD>.
        const Item errcode = Item::make_binary({1});
        const std::optional<Item> reply_body =
            Item::make_list({errcode, Dispatcher::make_s9_body(msg)});
        respond(header, 9, 7, reply_body);
        return;
    }

    std::printf("[gem] <- S%dF%d w=%d sys=0x%08X body=%zu B\n", header.stream,
                header.function, header.wbit ? 1 : 0, header.system_bytes, body.size());
    std::fflush(stdout);

    if (!header.wbit) {
        on_secondary(msg);
        return;
    }

    const Reply reply = dispatcher_.dispatch(msg);
    if (!reply.send) return;

    if (respond(header, reply.stream, reply.function, reply.body)) {
        std::printf("[gem] -> S%uF%u\n", reply.stream, reply.function);
    } else {
        std::printf("[gem] -> S%uF%u FAILED\n", reply.stream, reply.function);
    }
    std::fflush(stdout);
}

void Server::on_secondary(const Message& msg) {
    TransactionTable::Entry entry;
    if (!transactions_.take(msg.system_bytes(), entry)) {
        std::printf("[gem] unexpected secondary S%dF%d sys=0x%08X\n", msg.stream(),
                    msg.function(), msg.system_bytes());
        std::fflush(stdout);
        return;
    }

    timers_.cancel(entry.timer_id);
    if (entry.on_reply) entry.on_reply(msg.system_bytes());
}

void Server::on_t3(std::uint32_t system_bytes) {
    TransactionTable::Entry entry;
    if (!transactions_.take(system_bytes, entry)) return;

    std::printf("[gem] T3 timeout: S%dF%d sys=0x%08X\n", entry.stream, entry.function,
                system_bytes);
    std::fflush(stdout);

    if (entry.on_timeout) entry.on_timeout(system_bytes);

    if (client_socket_ != 0 && selected_) {
        Header notify;
        notify.session_id = 0xFFFF;
        notify.wbit = false;
        notify.stream = 9;
        notify.function = 9;
        notify.stype = static_cast<std::uint8_t>(SType::Data);
        notify.system_bytes = transactions_.allocate_system_bytes();
        send_raw(notify, std::vector<std::uint8_t>(entry.header_bytes.begin(),
                                                   entry.header_bytes.end()));
    }
}

bool Server::send_primary(std::uint8_t stream, std::uint8_t function, const Item& body,
                          TransactionTable::ReplyCallback on_reply,
                          TransactionTable::TimeoutCallback on_timeout) {
    if (client_socket_ == 0 || !selected_) return false;

    Header header;
    header.session_id = session_id_;
    header.wbit = true;
    header.stream = stream;
    header.function = function;
    header.ptype = 0;
    header.stype = static_cast<std::uint8_t>(SType::Data);
    header.system_bytes = transactions_.allocate_system_bytes();

    if (!send_raw(header, encode_item(body))) return false;

    TransactionTable::Entry entry;
    entry.stream = stream;
    entry.function = function;
    entry.header_bytes = encode_header(header);
    entry.on_reply = std::move(on_reply);
    entry.on_timeout = std::move(on_timeout);

    const std::uint32_t sys = header.system_bytes;
    entry.timer_id = timers_.schedule(t3_, [this, sys] { on_t3(sys); });
    transactions_.add(sys, std::move(entry));
    return true;
}

// ---- Sender ---------------------------------------------------------------

bool Server::send(std::uint8_t stream, std::uint8_t function, const Item& body) {
    // Events and alarms are fire-and-forget. T3 still runs, so a host that never
    // acknowledges surfaces as S9F9 instead of disappearing, but no callback is
    // needed for the reply.
    return send_primary(stream, function, body, {}, {});
}

bool Server::ready() const {
    return client_socket_ != 0 && selected_;
}

bool Server::respond(const Header& request, std::uint8_t stream, std::uint8_t function,
                     const std::optional<Item>& body) {
    Header reply;
    reply.session_id = request.session_id;
    reply.wbit = false;
    reply.stream = stream;
    reply.function = function;
    reply.ptype = 0;
    reply.stype = static_cast<std::uint8_t>(SType::Data);
    reply.system_bytes = request.system_bytes;

    return send_raw(reply, body ? encode_item(*body) : std::vector<std::uint8_t>{});
}

bool Server::send_control(SType stype, std::uint32_t system_bytes) {
    Header header;
    header.session_id = 0xFFFF; // mandatory for control messages per SEMI E37
    header.wbit = false;
    header.stream = 0;
    header.function = 0;
    header.ptype = 0;
    header.stype = static_cast<std::uint8_t>(stype);
    header.system_bytes = system_bytes;
    return send_raw(header, {});
}

bool Server::send_raw(const Header& header, const std::vector<std::uint8_t>& body) {
    if (client_socket_ == 0) return false;
    const auto frame = build_frame(header, body);
    return send_all(static_cast<SOCKET>(client_socket_), frame.data(), frame.size());
}

} // namespace secs::hsms
