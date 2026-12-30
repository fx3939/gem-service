#pragma once
// SxFy routing plus automatic S9 error replies (SEMI E5).

#include "core/message.h"

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <utility>

namespace secs {

/// What the session should send back.
///
/// The dispatcher pre-fills `stream` / `function` / `send` from the request
/// before invoking a handler, so a handler usually only has to set `body`.
struct Reply {
    bool send = false;
    std::uint8_t stream = 0;
    std::uint8_t function = 0;
    std::optional<Item> body; // nullopt = no data body
};

class Dispatcher {
public:
    using Handler = std::function<void(const Message&, Reply&)>;

    void on(std::uint8_t stream, std::uint8_t function, Handler handler);

    /// Route a primary message. When no handler is registered this returns an
    /// S9F3 (unknown stream) or S9F5 (unknown function) reply instead.
    Reply dispatch(const Message& msg) const;

    bool has_stream(std::uint8_t stream) const;

    /// MHEAD for S9 replies: the offending message's 10 header bytes as B[10].
    static Item make_s9_body(const Message& offending);

private:
    std::map<std::pair<std::uint8_t, std::uint8_t>, Handler> handlers_;
};

} // namespace secs
