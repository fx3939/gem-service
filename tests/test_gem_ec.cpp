#include "test.h"

#include "core/dispatcher.h"
#include "gem/equipment.h"
#include "gem/variable.h"

#include <cstdint>
#include <utility>
#include <vector>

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

/// S2F13 body: the ECIDs to read (empty = every constant).
Item read_constants(std::vector<std::uint32_t> ids) {
    return Item::make_list({Item::make_u4(std::move(ids))});
}

/// S2F15 body from (ecid, value) pairs.
Item write_constants(std::vector<std::pair<std::uint32_t, std::uint32_t>> entries) {
    Item::List list;
    for (const auto& e : entries) {
        list.push_back(Item::make_list({
            Item::make_u4({e.first}),
            Item::make_u4({e.second}),
        }));
    }
    return Item::make_list(std::move(list));
}

std::uint8_t first_byte(const Item& item) {
    const auto bytes = item.bytes();
    return bytes.empty() ? std::uint8_t{0xFF} : bytes.front();
}

} // namespace

TEST_CASE(s2f13_with_an_empty_list_returns_every_constant) {
    Dispatcher dispatcher;
    Equipment equipment(dispatcher);

    const Reply reply = dispatcher.dispatch(primary(2, 13, read_constants({})));
    CHECK(reply.send);
    CHECK(reply.function == 14);
    CHECK(reply.body->is_list());

    // seed_variables() defines exactly one equipment constant (ECID 1001).
    CHECK(reply.body->elements().size() == 1);
    CHECK(reply.body->elements()[0].to_u4().at(0) == 1000u);
}

TEST_CASE(s2f13_returns_the_requested_values) {
    Dispatcher dispatcher;
    Equipment equipment(dispatcher);

    const Reply reply = dispatcher.dispatch(primary(2, 13, read_constants({1001})));
    CHECK(reply.body->elements().size() == 1);
    CHECK(reply.body->elements()[0].format() == Format::U4);
    CHECK(reply.body->elements()[0].to_u4().at(0) == 1000u);
}

TEST_CASE(s2f13_unknown_id_yields_an_empty_value) {
    Dispatcher dispatcher;
    Equipment equipment(dispatcher);

    const Reply reply = dispatcher.dispatch(primary(2, 13, read_constants({1001, 4242})));
    // The count still matches the request so the host can pair them up.
    CHECK(reply.body->elements().size() == 2);
    CHECK(reply.body->elements()[0].to_u4().at(0) == 1000u);
    CHECK(reply.body->elements()[1].ascii().empty());
}

TEST_CASE(s2f15_updates_a_writable_constant) {
    Dispatcher dispatcher;
    Equipment equipment(dispatcher);

    const Reply reply = dispatcher.dispatch(primary(2, 15, write_constants({{1001, 500}})));
    CHECK(reply.send);
    CHECK(reply.function == 16);
    CHECK(first_byte(*reply.body) == 0); // EAC: accepted

    const Variable* ec = equipment.variables().find(1001);
    CHECK(ec != nullptr);
    CHECK(ec->value.to_u4().at(0) == 500u);
}

TEST_CASE(s2f15_rejects_an_unknown_constant_with_eac_2) {
    Dispatcher dispatcher;
    Equipment equipment(dispatcher);

    const Reply reply = dispatcher.dispatch(primary(2, 15, write_constants({{9999, 1}})));
    CHECK(first_byte(*reply.body) == 2);
}

TEST_CASE(s2f15_rejects_a_read_only_variable_with_eac_3) {
    Dispatcher dispatcher;
    Equipment equipment(dispatcher);

    // SVID 1 (WaferCount) is a status variable, read-only.
    const Reply reply = dispatcher.dispatch(primary(2, 15, write_constants({{1, 7}})));
    CHECK(first_byte(*reply.body) == 3);

    const Variable* sv = equipment.variables().find(1);
    CHECK(sv->value.to_u4().at(0) == 0u); // unchanged
}

TEST_CASE(s2f15_applies_nothing_when_one_entry_is_rejected) {
    Dispatcher dispatcher;
    Equipment equipment(dispatcher);

    // A good entry followed by a bad one: the whole message must be refused so
    // the equipment never lands in a half-updated state.
    const Reply reply =
        dispatcher.dispatch(primary(2, 15, write_constants({{1001, 500}, {9999, 1}})));
    CHECK(first_byte(*reply.body) == 2);

    const Variable* ec = equipment.variables().find(1001);
    CHECK(ec->value.to_u4().at(0) == 1000u); // still the seeded value
}

TEST_CASE(s2f15_rejects_a_malformed_body) {
    Dispatcher dispatcher;
    Equipment equipment(dispatcher);

    // Entry that is not a two-element list.
    const Item body = Item::make_list({
        Item::make_list({Item::make_u4({1001})}),
    });
    const Reply reply = dispatcher.dispatch(primary(2, 15, body));
    CHECK(first_byte(*reply.body) == 1);
}

TEST_CASE(s2f13_reflects_a_value_written_by_s2f15) {
    Dispatcher dispatcher;
    Equipment equipment(dispatcher);

    dispatcher.dispatch(primary(2, 15, write_constants({{1001, 42}})));
    const Reply reply = dispatcher.dispatch(primary(2, 13, read_constants({1001})));
    CHECK(reply.body->elements()[0].to_u4().at(0) == 42u);
}
