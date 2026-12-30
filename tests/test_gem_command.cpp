#include "test.h"

#include "core/dispatcher.h"
#include "core/sender.h"
#include "gem/equipment.h"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

using namespace secs;
using namespace secs::gem;

namespace {

struct FakeSender : Sender {
    bool is_ready = true;
    int calls = 0;
    Item last_body;
    bool send(std::uint8_t, std::uint8_t, const Item& body) override {
        ++calls;
        last_body = body;
        return is_ready;
    }
    bool ready() const override { return is_ready; }
};

Message primary(std::uint8_t stream, std::uint8_t function, Item body = {}) {
    Message msg;
    msg.header.session_id = 1;
    msg.header.stream = stream;
    msg.header.function = function;
    msg.header.wbit = true;
    msg.header.stype = 0;
    msg.header.system_bytes = 1;
    msg.body = std::move(body);
    return msg;
}

/// S2F41 body: RCMD plus optional name/value pairs.
Item command(const std::string& rcmd,
             std::vector<std::pair<std::string, std::string>> params = {}) {
    Item::List entries;
    for (const auto& p : params) {
        entries.push_back(Item::make_list({
            Item::make_ascii(p.first),
            Item::make_ascii(p.second),
        }));
    }
    return Item::make_list({
        Item::make_ascii(rcmd),
        Item::make_list(std::move(entries)),
    });
}

std::uint8_t hcack(const Reply& reply) {
    // S2F42 is <L[2] <B HCACK> <L[n] ...>>, so the code is the first element of
    // the list, not the item's payload.
    if (!reply.body || !reply.body->is_list()) return 0xFF;
    const auto& top = reply.body->elements();
    if (top.empty()) return 0xFF;
    const auto bytes = top[0].bytes();
    return bytes.empty() ? std::uint8_t{0xFF} : bytes.front();
}

} // namespace

TEST_CASE(s2f41_unknown_command_returns_hcack_1) {
    Dispatcher dispatcher;
    Equipment equipment(dispatcher);

    const Reply reply = dispatcher.dispatch(primary(2, 41, command("NOPE")));
    CHECK(reply.send);
    CHECK(reply.function == 42);
    CHECK(hcack(reply) == 1);
}

TEST_CASE(s2f41_registered_command_returns_hcack_0) {
    Dispatcher dispatcher;
    Equipment equipment(dispatcher);

    int calls = 0;
    equipment.register_command("START", [&calls](const Equipment::CommandParams&) {
        ++calls;
        return true;
    });

    const Reply reply = dispatcher.dispatch(primary(2, 41, command("START")));
    CHECK(hcack(reply) == 0);
    CHECK(calls == 1);
}

TEST_CASE(s2f41_refused_command_returns_hcack_2) {
    Dispatcher dispatcher;
    Equipment equipment(dispatcher);

    equipment.register_command("STOP", [](const Equipment::CommandParams&) {
        return false; // "cannot do now"
    });

    const Reply reply = dispatcher.dispatch(primary(2, 41, command("STOP")));
    CHECK(hcack(reply) == 2);
}

TEST_CASE(s2f41_hands_the_parameters_to_the_handler) {
    Dispatcher dispatcher;
    Equipment equipment(dispatcher);

    Equipment::CommandParams seen;
    equipment.register_command("LOAD", [&seen](const Equipment::CommandParams& params) {
        seen = params;
        return true;
    });

    const Reply reply =
        dispatcher.dispatch(primary(2, 41, command("LOAD", {{"SLOT", "3"}, {"RECIPE", "A1"}})));
    CHECK(hcack(reply) == 0);
    CHECK(seen.size() == 2);
    CHECK(seen[0].first == "SLOT" && seen[0].second == "3");
    CHECK(seen[1].first == "RECIPE" && seen[1].second == "A1");
}

TEST_CASE(s2f41_rejects_a_malformed_body) {
    Dispatcher dispatcher;
    Equipment equipment(dispatcher);

    // Missing the parameter list entirely.
    const Reply reply = dispatcher.dispatch(primary(2, 41, Item::make_list({})));
    CHECK(hcack(reply) == 3);
}

TEST_CASE(s2f41_rejects_a_non_ascii_command_name) {
    Dispatcher dispatcher;
    Equipment equipment(dispatcher);

    const Item body = Item::make_list({
        Item::make_u4({7}), // RCMD must be <A>
        Item::make_list({}),
    });
    const Reply reply = dispatcher.dispatch(primary(2, 41, body));
    CHECK(hcack(reply) == 3);
}

TEST_CASE(s2f41_command_can_raise_an_event) {
    Dispatcher dispatcher;
    Equipment equipment(dispatcher);

    FakeSender sender;
    equipment.set_sender(&sender);
    equipment.reports().enable_all(true);

    equipment.register_command("TRIGGER", [&equipment](const Equipment::CommandParams& params) {
        for (const auto& p : params) {
            if (p.first == "CEID") return equipment.post_event(std::stoul(p.second));
        }
        return false;
    });

    const Reply reply = dispatcher.dispatch(primary(2, 41, command("TRIGGER", {{"CEID", "2001"}})));
    CHECK(hcack(reply) == 0);
    CHECK(sender.calls == 1);

    // The event that the command raised carries the requested CEID.
    CHECK(sender.last_body.elements()[1].to_u4().at(0) == 2001u);
}
