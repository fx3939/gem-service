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
    std::uint8_t last_stream = 0xFF;
    std::uint8_t last_function = 0xFF;
    Item last_body;
    bool send(std::uint8_t stream, std::uint8_t function, const Item& body) override {
        ++calls;
        last_stream = stream;
        last_function = function;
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

/// S5F3 body: enable/disable for the given ids (empty = every alarm).
Item enable_alarms(bool on, std::vector<std::uint32_t> alids) {
    return Item::make_list({
        Item::make_boolean({on}),
        Item::make_list({Item::make_u4(std::move(alids))}),
    });
}

/// S5F5 body: the ids to report (empty = every alarm in state).
Item list_alarms(std::vector<std::uint32_t> alids) {
    return Item::make_list({Item::make_u4(std::move(alids))});
}

std::uint8_t first_byte(const Item& item) {
    const auto bytes = item.bytes();
    return bytes.empty() ? std::uint8_t{0xFF} : bytes.front();
}

} // namespace

TEST_CASE(post_alarm_refuses_an_unknown_alid) {
    Dispatcher dispatcher;
    Equipment equipment(dispatcher);

    FakeSender sender;
    equipment.set_sender(&sender);

    CHECK(!equipment.post_alarm(9999, true));
    CHECK(sender.calls == 0);
}

TEST_CASE(post_alarm_sends_s5f1_with_alcd_and_text) {
    Dispatcher dispatcher;
    Equipment equipment(dispatcher);

    FakeSender sender;
    equipment.set_sender(&sender);

    CHECK(equipment.post_alarm(1001, true));
    CHECK(sender.calls == 1);
    CHECK(sender.last_stream == 5);
    CHECK(sender.last_function == 1);

    // S5F1: <L[3] <B ALCD> <U4 ALID> <A ALTX>>
    const auto& top = sender.last_body.elements();
    CHECK(top.size() == 3);
    CHECK(top[0].bytes().size() == 1);
    CHECK(top[1].to_u4().at(0) == 1001u);
    CHECK(top[2].ascii() == "Wafer break");
}

TEST_CASE(alcd_sets_bit7_on_set_and_clears_it_on_clear) {
    Dispatcher dispatcher;
    Equipment equipment(dispatcher);

    FakeSender sender;
    equipment.set_sender(&sender);

    CHECK(equipment.post_alarm(1001, true));           // category 1
    const std::uint8_t set_code = first_byte(sender.last_body.elements()[0]);
    CHECK((set_code & 0x80) != 0);                     // set bit
    CHECK((set_code & 0x7F) == 1);                     // category

    CHECK(equipment.post_alarm(1001, false));
    const std::uint8_t clear_code = first_byte(sender.last_body.elements()[0]);
    CHECK((clear_code & 0x80) == 0);                   // cleared
    CHECK((clear_code & 0x7F) == 1);                   // category unchanged
}

TEST_CASE(alarm_state_is_recorded_even_when_sending_is_disabled) {
    Dispatcher dispatcher;
    Equipment equipment(dispatcher);

    FakeSender sender;
    equipment.set_sender(&sender);

    equipment.alarms().enable(1001, false);

    CHECK(!equipment.post_alarm(1001, true));          // not reported...
    CHECK(sender.calls == 0);
    CHECK(equipment.alarms().is_active(1001));         // ...but state changed
}

TEST_CASE(s5f3_disables_alarm_sending) {
    Dispatcher dispatcher;
    Equipment equipment(dispatcher);

    FakeSender sender;
    equipment.set_sender(&sender);

    const Reply reply = dispatcher.dispatch(primary(5, 3, enable_alarms(false, {1001})));
    CHECK(reply.send);
    CHECK(reply.function == 4);
    CHECK(first_byte(*reply.body) == 0);               // ACKC5 = 0

    CHECK(!equipment.post_alarm(1001, true));
    CHECK(sender.calls == 0);

    // A different alarm is unaffected.
    CHECK(equipment.post_alarm(1002, true));
    CHECK(sender.calls == 1);
}

TEST_CASE(s5f3_with_an_empty_list_covers_every_alarm) {
    Dispatcher dispatcher;
    Equipment equipment(dispatcher);

    FakeSender sender;
    equipment.set_sender(&sender);

    dispatcher.dispatch(primary(5, 3, enable_alarms(false, {})));
    CHECK(!equipment.post_alarm(1001, true));
    CHECK(!equipment.post_alarm(1002, true));
    CHECK(sender.calls == 0);
}

TEST_CASE(s5f5_lists_only_alarms_currently_in_state) {
    Dispatcher dispatcher;
    Equipment equipment(dispatcher);

    FakeSender sender;
    equipment.set_sender(&sender);

    equipment.post_alarm(1002, true);
    equipment.post_alarm(1003, true);
    equipment.post_alarm(1003, false);                 // cleared again

    const Reply reply = dispatcher.dispatch(primary(5, 5, list_alarms({})));
    CHECK(reply.send);
    CHECK(reply.function == 6);

    // S5F6: <L[n] <L[3] <U4 ALID> <B ALCD> <A ALTX>>>>
    const auto& entries = reply.body->elements();
    CHECK(entries.size() == 1);
    const auto& entry = entries[0].elements();
    CHECK(entry.size() == 3);
    CHECK(entry[0].to_u4().at(0) == 1002u);
    CHECK((first_byte(entry[1]) & 0x80) != 0);
    CHECK(entry[2].ascii() == "Tray empty");
}

TEST_CASE(s5f5_honours_the_requested_ids) {
    Dispatcher dispatcher;
    Equipment equipment(dispatcher);

    FakeSender sender;
    equipment.set_sender(&sender);

    equipment.post_alarm(1001, true);
    equipment.post_alarm(1002, true);

    const Reply reply = dispatcher.dispatch(primary(5, 5, list_alarms({1002})));
    const auto& entries = reply.body->elements();
    CHECK(entries.size() == 1);
    CHECK(entries[0].elements()[0].to_u4().at(0) == 1002u);
}

TEST_CASE(s5f5_returns_an_empty_list_when_nothing_is_active) {
    Dispatcher dispatcher;
    Equipment equipment(dispatcher);

    const Reply reply = dispatcher.dispatch(primary(5, 5, list_alarms({})));
    CHECK(reply.function == 6);
    CHECK(reply.body->is_list());
    CHECK(reply.body->elements().empty());
}

TEST_CASE(alarm_command_raises_and_clears_through_s2f41) {
    Dispatcher dispatcher;
    Equipment equipment(dispatcher);

    FakeSender sender;
    equipment.set_sender(&sender);

    equipment.register_command("ALARM", [&equipment](const Equipment::CommandParams& params) {
        std::uint32_t alid = 0;
        bool on = true;
        for (const auto& p : params) {
            if (p.first == "ALID") alid = static_cast<std::uint32_t>(std::stoul(p.second));
            if (p.first == "STATE") on = (p.second != "OFF");
        }
        if (alid == 0) return false;
        return equipment.post_alarm(alid, on);
    });

    const Item raise_alarm = Item::make_list({
        Item::make_ascii("ALARM"),
        Item::make_list({Item::make_list({Item::make_ascii("ALID"), Item::make_ascii("1003")})}),
    });
    const Reply reply = dispatcher.dispatch(primary(2, 41, raise_alarm));
    CHECK(first_byte(reply.body->elements()[0]) == 0); // HCACK = 0
    CHECK(sender.calls == 1);
    CHECK(sender.last_stream == 5);
    CHECK(equipment.alarms().is_active(1003));
}
