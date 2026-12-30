#include "test.h"

#include "core/dispatcher.h"

#include <cstdint>

using namespace secs;

namespace {

Message make_primary(std::uint8_t stream, std::uint8_t function, bool wbit = true) {
    Message msg;
    msg.header.session_id = 1;
    msg.header.stream = stream;
    msg.header.function = function;
    msg.header.wbit = wbit;
    msg.header.stype = 0;
    msg.header.system_bytes = 0x11223344;
    for (std::size_t i = 0; i < msg.header_bytes.size(); ++i)
        msg.header_bytes[i] = static_cast<std::uint8_t>(i);
    return msg;
}

} // namespace

TEST_CASE(dispatch_calls_registered_handler) {
    Dispatcher dispatcher;
    bool called = false;

    dispatcher.on(1, 1, [&](const Message&, Reply& reply) {
        called = true;
        reply.body = std::nullopt;
    });

    const Reply reply = dispatcher.dispatch(make_primary(1, 1));

    CHECK(called);
    CHECK(reply.send);
    CHECK(reply.stream == 1);
    CHECK(reply.function == 2); // secondary is always primary + 1
    CHECK(!reply.body.has_value());
}

TEST_CASE(dispatch_handler_can_supply_body) {
    Dispatcher dispatcher;
    dispatcher.on(2, 17, [](const Message&, Reply& reply) {
        reply.body = Item::make_ascii("20261107");
    });

    const Reply reply = dispatcher.dispatch(make_primary(2, 17));
    CHECK(reply.send);
    CHECK(reply.function == 18);
    CHECK(reply.body.has_value());
    CHECK(reply.body->ascii() == "20261107");
}

TEST_CASE(dispatch_stays_silent_when_wbit_is_clear) {
    Dispatcher dispatcher;
    dispatcher.on(1, 1, [](const Message&, Reply&) {});

    const Reply reply = dispatcher.dispatch(make_primary(1, 1, false));
    CHECK(!reply.send);
}

TEST_CASE(dispatch_unknown_function_replies_s9f5) {
    Dispatcher dispatcher;
    dispatcher.on(1, 1, [](const Message&, Reply&) {});

    const Reply reply = dispatcher.dispatch(make_primary(1, 99));

    CHECK(reply.send);
    CHECK(reply.stream == 9);
    CHECK(reply.function == 5);
    CHECK(reply.body.has_value());
    CHECK(reply.body->format() == Format::Binary);
    CHECK(reply.body->bytes().size() == hsms::kHeaderSize);
}

TEST_CASE(dispatch_unknown_stream_replies_s9f3) {
    Dispatcher dispatcher;
    dispatcher.on(1, 1, [](const Message&, Reply&) {});

    const Reply reply = dispatcher.dispatch(make_primary(7, 1));

    CHECK(reply.send);
    CHECK(reply.stream == 9);
    CHECK(reply.function == 3);
}

TEST_CASE(dispatch_unexpected_secondary_is_ignored) {
    Dispatcher dispatcher;

    const Reply reply = dispatcher.dispatch(make_primary(1, 2, false));
    CHECK(!reply.send);
}

TEST_CASE(s9_body_echoes_offending_header) {
    const Message offending = make_primary(6, 11);

    const Item body = Dispatcher::make_s9_body(offending);
    CHECK(body.format() == Format::Binary);

    const auto bytes = body.bytes();
    CHECK(bytes.size() == hsms::kHeaderSize);
    for (std::size_t i = 0; i < bytes.size(); ++i)
        CHECK(bytes[i] == static_cast<std::uint8_t>(i));
}

TEST_CASE(has_stream_reflects_registration) {
    Dispatcher dispatcher;
    dispatcher.on(5, 1, [](const Message&, Reply&) {});

    CHECK(dispatcher.has_stream(5));
    CHECK(!dispatcher.has_stream(6));
}
