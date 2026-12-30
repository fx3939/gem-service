#pragma once
// HSMS (SEMI E37) session server.
//
// Single session, single thread. I/O is driven by select() so the timer
// service can expire T3 / T7 deadlines without a second thread -- which keeps
// the GEM state machine free of locking once it lands in M3.

#include "core/sender.h"

#include "core/dispatcher.h"
#include "core/message.h"
#include "core/timer.h"
#include "core/transaction.h"
#include "transport/frame.h"

#include <array>
#include <chrono>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <vector>

namespace secs::hsms {

using ConnectionId = std::uintptr_t;

class Server : public Sender {
public:
    Server(std::uint16_t port, const Dispatcher& dispatcher);
    ~Server();

    Server(const Server&) = delete;
    Server& operator=(const Server&) = delete;

    void run();
    void stop();

    // ---- Sender -------------------------------------------------------
    bool send(std::uint8_t stream, std::uint8_t function, const Item& body) override;
    bool ready() const override;

    bool is_selected() const { return selected_; }
    bool has_session() const { return client_socket_ != 0; }

    /// Device id used in the Session ID field of data messages.
    void set_session_id(std::uint16_t id) { session_id_ = id; }

    // SEMI E37 defaults; fabs with tighter budgets can shorten these.
    void set_t3(std::chrono::milliseconds value) { t3_ = value; }
    void set_t7(std::chrono::milliseconds value) { t7_ = value; }

    /// Send a primary and register it for a T3 reply wait.
    bool send_primary(std::uint8_t stream, std::uint8_t function, const Item& body,
                      TransactionTable::ReplyCallback on_reply,
                      TransactionTable::TimeoutCallback on_timeout);

private:
    void accept_client();
    void close_client(const char* reason);
    void read_client();
    void consume_frames();

    void on_frame(const Header& header,
                  const std::array<std::uint8_t, kHeaderSize>& header_bytes,
                  std::span<const std::uint8_t> body);
    void on_data(const Header& header,
                 const std::array<std::uint8_t, kHeaderSize>& header_bytes,
                 std::span<const std::uint8_t> body);
    void on_secondary(const Message& msg);
    void on_t3(std::uint32_t system_bytes);

    bool respond(const Header& request, std::uint8_t stream, std::uint8_t function,
                 const std::optional<Item>& body);
    bool send_control(SType stype, std::uint32_t system_bytes);
    bool send_raw(const Header& header, const std::vector<std::uint8_t>& body);

    void arm_t7();

    std::uint16_t port_;
    const Dispatcher& dispatcher_;

    ConnectionId listen_socket_ = 0;
    ConnectionId client_socket_ = 0;
    std::uint16_t session_id_ = 1;

    bool running_ = false;
    bool selected_ = false;
    bool winsock_ready_ = false;

    std::vector<std::uint8_t> rx_;
    TimerService timers_;
    TransactionTable transactions_;
    TimerService::TimerId t7_timer_ = 0;

    std::chrono::milliseconds t3_{45000};
    std::chrono::milliseconds t7_{10000};
};

} // namespace secs::hsms
