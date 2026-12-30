#include "core/dispatcher.h"

#include <vector>

namespace secs {

void Dispatcher::on(std::uint8_t stream, std::uint8_t function, Handler handler) {
    handlers_[{stream, function}] = std::move(handler);
}

bool Dispatcher::has_stream(std::uint8_t stream) const {
    const auto first = handlers_.lower_bound({stream, std::uint8_t{0}});
    return first != handlers_.end() && first->first.first == stream;
}

Item Dispatcher::make_s9_body(const Message& offending) {
    return Item::make_binary(std::vector<std::uint8_t>(offending.header_bytes.begin(),
                                                       offending.header_bytes.end()));
}

Reply Dispatcher::dispatch(const Message& msg) const {
    const auto it = handlers_.find({msg.stream(), msg.function()});

    if (it != handlers_.end()) {
        Reply reply;
        reply.send = msg.wbit();
        reply.stream = msg.stream();
        // Secondary function is always primary + 1; clamp so F255 cannot wrap.
        reply.function = msg.function() == 255 ? 255 : static_cast<std::uint8_t>(msg.function() + 1);

        it->second(msg, reply);

        // A handler must not turn a no-reply request into a reply.
        if (!msg.wbit()) reply.send = false;
        return reply;
    }

    // Secondary we never asked for, or a primary we cannot answer.
    if (!msg.wbit()) return Reply{};

    Reply error;
    error.send = true;
    error.stream = 9;
    // Stream known but function not registered -> S9F5, otherwise S9F3.
    error.function = has_stream(msg.stream()) ? 5 : 3;
    error.body = make_s9_body(msg);
    return error;
}

} // namespace secs
