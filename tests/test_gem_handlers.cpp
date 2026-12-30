#include "test.h"

#include "core/dispatcher.h"
#include "gem/equipment.h"

#include <string>

using namespace secs;
using namespace secs::gem;

namespace {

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

/// COMMACK / OFLACK / ONLACK are <B[1]> per E5, not <U1>.
std::uint8_t ack_code(const Item& item) {
    const auto bytes = item.bytes();
    return bytes.empty() ? std::uint8_t{0xFF} : bytes.front();
}

} // namespace

TEST_CASE(s1f1_returns_model_and_software_version) {
    Dispatcher dispatcher;
    Equipment equipment(dispatcher, "EQP-1", "1.2.3");

    const Reply reply = dispatcher.dispatch(primary(1, 1));
    CHECK(reply.send);
    CHECK(reply.function == 2);
    CHECK(reply.body.has_value());
    CHECK(reply.body->is_list());
    CHECK(reply.body->elements().size() == 2);
    CHECK(reply.body->elements()[0].ascii() == "EQP-1");
    CHECK(reply.body->elements()[1].ascii() == "1.2.3");
}

TEST_CASE(s1f13_establishes_communication) {
    Dispatcher dispatcher;
    Equipment equipment(dispatcher);

    const Item host = Item::make_list({Item::make_ascii("HOST"),
                                       Item::make_ascii("1.0")});
    const Reply reply = dispatcher.dispatch(primary(1, 13, host));

    CHECK(reply.function == 14);
    CHECK(reply.body.has_value());
    const auto& elements = reply.body->elements();
    CHECK(elements.size() == 2);
    CHECK(ack_code(elements[0]) == 0); // COMMACK accepted
    CHECK(equipment.comm_state() == CommState::EnabledCommunicating);
}

TEST_CASE(s1f13_is_denied_while_disabled) {
    Dispatcher dispatcher;
    Equipment equipment(dispatcher);
    equipment.disable_communications();

    const Reply reply = dispatcher.dispatch(primary(1, 13));

    CHECK(ack_code(reply.body->elements()[0]) == 1); // COMMACK denied
    CHECK(equipment.comm_state() == CommState::Disabled);
}

TEST_CASE(s1f15_offline_ack_codes) {
    Dispatcher dispatcher;
    Equipment equipment(dispatcher);

    auto reply = dispatcher.dispatch(primary(1, 15));
    CHECK(ack_code(*reply.body) == 2); // already off-line

    equipment.set_online_remote();
    reply = dispatcher.dispatch(primary(1, 15));
    CHECK(ack_code(*reply.body) == 0); // accepted
    CHECK(equipment.control_state() == ControlState::Offline);
}

TEST_CASE(s1f17_online_ack_codes) {
    Dispatcher dispatcher;
    Equipment equipment(dispatcher);

    auto reply = dispatcher.dispatch(primary(1, 17));
    CHECK(ack_code(*reply.body) == 0); // accepted
    CHECK(equipment.control_state() == ControlState::OnlineRemote);

    reply = dispatcher.dispatch(primary(1, 17));
    CHECK(ack_code(*reply.body) == 2); // already on-line
}

TEST_CASE(s1f3_empty_request_returns_every_status_variable) {
    Dispatcher dispatcher;
    Equipment equipment(dispatcher);

    const Reply reply = dispatcher.dispatch(primary(1, 3));

    CHECK(reply.function == 4);
    CHECK(reply.body->is_list());
    CHECK(reply.body->elements().size() ==
          equipment.variables().all(VarKind::Status).size());
}

TEST_CASE(s1f3_returns_requested_variable_value) {
    Dispatcher dispatcher;
    Equipment equipment(dispatcher);

    const Item request = Item::make_list({Item::make_u4({2})}); // LastResult
    const Reply reply = dispatcher.dispatch(primary(1, 3, request));

    CHECK(reply.body->elements().size() == 1);
    CHECK(reply.body->elements()[0].ascii() == "NONE");
}

TEST_CASE(s1f3_unknown_vid_returns_empty_value) {
    Dispatcher dispatcher;
    Equipment equipment(dispatcher);

    const Item request = Item::make_list({Item::make_u4({4242})});
    const Reply reply = dispatcher.dispatch(primary(1, 3, request));

    CHECK(reply.body->elements().size() == 1);
    CHECK(reply.body->elements()[0].ascii().empty());
}

TEST_CASE(s1f11_returns_namelist_entries) {
    Dispatcher dispatcher;
    Equipment equipment(dispatcher);

    const Item request = Item::make_list({Item::make_u4({1})});
    const Reply reply = dispatcher.dispatch(primary(1, 11, request));

    CHECK(reply.function == 12);
    CHECK(reply.body->elements().size() == 1);

    const auto& entry = reply.body->elements()[0];
    CHECK(entry.is_list());
    CHECK(entry.elements().size() == 3);
    CHECK(entry.elements()[0].to_u4()[0] == 1);
    CHECK(entry.elements()[1].ascii() == "WaferCount");
    CHECK(entry.elements()[2].ascii() == "wafers");
}

TEST_CASE(s2f17_returns_sixteen_character_timestamp) {
    Dispatcher dispatcher;
    Equipment equipment(dispatcher);

    const Reply reply = dispatcher.dispatch(primary(2, 17));

    CHECK(reply.function == 18);
    CHECK(reply.body.has_value());
    CHECK(reply.body->ascii().size() == 16);

    // YYYYMMDD prefix must look like a plausible year.
    const std::string stamp(reply.body->ascii());
    CHECK(stamp.substr(0, 2) == "20");
}
