#include "test.h"

#include "core/dispatcher.h"
#include "core/sender.h"
#include "gem/equipment.h"

#include <cstdint>
#include <utility>
#include <vector>

using namespace secs;
using namespace secs::gem;

namespace {

/// Records what gem tried to send instead of touching a socket.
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

/// ACKC6 is <B[1]>.
std::uint8_t ack_code(const Reply& reply) {
    const auto bytes = reply.body->bytes();
    return bytes.empty() ? std::uint8_t{0xFF} : bytes.front();
}

/// S2F33 body with one report: rptid -> vids.
Item define_report(std::uint32_t rptid, std::vector<std::uint32_t> vids) {
    return Item::make_list({
        Item::make_u4({0}),
        Item::make_list({Item::make_list({
            Item::make_u4({rptid}),
            Item::make_list({Item::make_u4(std::move(vids))}),
        })}),
    });
}

/// S2F35 body with one link: ceid -> report ids.
Item link_event(std::uint32_t ceid, std::vector<std::uint32_t> rptids) {
    return Item::make_list({
        Item::make_u4({0}),
        Item::make_list({Item::make_list({
            Item::make_u4({ceid}),
            Item::make_list({Item::make_u4(std::move(rptids))}),
        })}),
    });
}

/// S2F37 body: enable/disable `ceids` (empty = every event).
Item enable_events(bool on, std::vector<std::uint32_t> ceids) {
    return Item::make_list({
        Item::make_boolean({on}),
        Item::make_list({Item::make_u4(std::move(ceids))}),
    });
}

} // namespace

// ---------------------------------------------------------------- direct API

TEST_CASE(post_event_is_refused_when_the_sender_is_not_ready) {
    Dispatcher dispatcher;
    Equipment equipment(dispatcher);

    FakeSender sender;
    sender.is_ready = false;
    equipment.set_sender(&sender);
    equipment.reports().enable_all(true);

    CHECK(!equipment.post_event(1001));
    CHECK(sender.calls == 0);
}

TEST_CASE(post_event_is_refused_without_a_sender) {
    Dispatcher dispatcher;
    Equipment equipment(dispatcher);
    equipment.reports().enable_all(true);

    // No set_sender() call: must not crash and must report failure.
    CHECK(!equipment.post_event(1001));
}

TEST_CASE(events_are_disabled_until_the_host_enables_them) {
    Dispatcher dispatcher;
    Equipment equipment(dispatcher);

    FakeSender sender;
    equipment.set_sender(&sender);

    // E30: reporting starts disabled, so an event raised now must be dropped.
    CHECK(!equipment.post_event(1001));
    CHECK(sender.calls == 0);

    equipment.reports().enable_all(true);
    CHECK(equipment.post_event(1001));
    CHECK(sender.calls == 1);
}

TEST_CASE(post_event_builds_an_s6f11_with_dataid_and_ceid) {
    Dispatcher dispatcher;
    Equipment equipment(dispatcher);

    FakeSender sender;
    equipment.set_sender(&sender);
    equipment.reports().enable_all(true);

    CHECK(equipment.post_event(1001));
    CHECK(sender.calls == 1);
    CHECK(sender.last_stream == 6);
    CHECK(sender.last_function == 11);

    // S6F11: <L[3] <U4 DATAID> <U4 CEID> <L[n] reports>>
    CHECK(sender.last_body.is_list());
    const auto& top = sender.last_body.elements();
    CHECK(top.size() == 3);

    CHECK(top[0].to_u4().at(0) == 0u);        // DATAID
    CHECK(top[1].to_u4().at(0) == 1001u);     // CEID
    CHECK(top[2].is_list());
    CHECK(top[2].elements().empty());         // nothing linked yet
}

TEST_CASE(post_event_encodes_explicit_report_entries) {
    Dispatcher dispatcher;
    Equipment equipment(dispatcher);

    FakeSender sender;
    equipment.set_sender(&sender);

    ReportData report;
    report.rptid = 7;
    report.values = Item::make_list({Item::make_u4({42}), Item::make_ascii("OK")});

    // The explicit overload bypasses the enable state on purpose.
    CHECK(equipment.post_event(2001, {report}));

    const auto& top = sender.last_body.elements();
    const auto& reports = top[2].elements();
    CHECK(reports.size() == 1);

    const auto& entry = reports[0].elements();
    CHECK(entry.size() == 2);
    CHECK(entry[0].to_u4().at(0) == 7u);

    const auto& values = entry[1].elements();
    CHECK(values.size() == 2);
    CHECK(values[0].to_u4().at(0) == 42u);
    CHECK(values[1].ascii() == "OK");
}

TEST_CASE(post_event_falls_back_to_an_empty_value_list) {
    Dispatcher dispatcher;
    Equipment equipment(dispatcher);

    FakeSender sender;
    equipment.set_sender(&sender);

    ReportData report;   // rptid 0, values left invalid
    report.rptid = 3;

    CHECK(equipment.post_event(2002, {report}));

    const auto& entry = sender.last_body.elements()[2].elements()[0].elements();
    CHECK(entry.size() == 2);
    CHECK(entry[1].is_list());
    CHECK(entry[1].elements().empty());
}

// ---------------------------------------------------------------- S2F33/35/37

TEST_CASE(s2f33_defines_a_report) {
    Dispatcher dispatcher;
    Equipment equipment(dispatcher);

    const Reply reply = dispatcher.dispatch(primary(2, 33, define_report(1, {1, 2})));
    CHECK(reply.send);
    CHECK(reply.function == 34);
    CHECK(ack_code(reply) == 0);
    CHECK(equipment.reports().report_count() == 1);
    CHECK(equipment.reports().report(1)->size() == 2);
}

TEST_CASE(s2f33_with_an_empty_list_drops_every_report) {
    Dispatcher dispatcher;
    Equipment equipment(dispatcher);

    dispatcher.dispatch(primary(2, 33, define_report(1, {1})));
    CHECK(equipment.reports().report_count() == 1);

    const Item empty = Item::make_list({
        Item::make_u4({0}),
        Item::make_list({}),
    });
    const Reply reply = dispatcher.dispatch(primary(2, 33, empty));
    CHECK(ack_code(reply) == 0);
    CHECK(equipment.reports().report_count() == 0);
}

TEST_CASE(s2f33_with_an_empty_vid_list_deletes_one_report) {
    Dispatcher dispatcher;
    Equipment equipment(dispatcher);

    dispatcher.dispatch(primary(2, 33, define_report(1, {1, 2})));
    dispatcher.dispatch(primary(2, 33, define_report(2, {3})));
    CHECK(equipment.reports().report_count() == 2);

    dispatcher.dispatch(primary(2, 33, define_report(1, {})));
    CHECK(equipment.reports().report_count() == 1);
    CHECK(equipment.reports().report(1) == nullptr);
    CHECK(equipment.reports().report(2) != nullptr);
}

TEST_CASE(s2f35_links_reports_to_an_event) {
    Dispatcher dispatcher;
    Equipment equipment(dispatcher);

    const Reply reply = dispatcher.dispatch(primary(2, 35, link_event(2001, {1, 2})));
    CHECK(reply.send);
    CHECK(reply.function == 36);
    CHECK(ack_code(reply) == 0);
    CHECK(equipment.reports().linked_event_count() == 1);
    CHECK(equipment.reports().links(2001)->size() == 2);
}

TEST_CASE(s2f37_enables_and_disables_specific_events) {
    Dispatcher dispatcher;
    Equipment equipment(dispatcher);

    CHECK(!equipment.reports().enabled(2001));

    dispatcher.dispatch(primary(2, 37, enable_events(true, {2001})));
    CHECK(equipment.reports().enabled(2001));
    CHECK(!equipment.reports().enabled(2002));

    dispatcher.dispatch(primary(2, 37, enable_events(false, {2001})));
    CHECK(!equipment.reports().enabled(2001));
}

TEST_CASE(s2f37_disable_all_overrides_a_specific_enable) {
    Dispatcher dispatcher;
    Equipment equipment(dispatcher);

    dispatcher.dispatch(primary(2, 37, enable_events(true, {2001})));
    CHECK(equipment.reports().enabled(2001));

    dispatcher.dispatch(primary(2, 37, enable_events(false, {})));
    CHECK(!equipment.reports().enabled(2001));
}

// ---------------------------------------------------------------- end to end

TEST_CASE(configured_event_carries_the_variable_values) {
    Dispatcher dispatcher;
    Equipment equipment(dispatcher);

    FakeSender sender;
    equipment.set_sender(&sender);

    // Host configures: report 1 = WaferCount + LastResult, linked to CEID 2001.
    CHECK(ack_code(dispatcher.dispatch(primary(2, 33, define_report(1, {1, 2})))) == 0);
    CHECK(ack_code(dispatcher.dispatch(primary(2, 35, link_event(2001, {1})))) == 0);
    CHECK(ack_code(dispatcher.dispatch(primary(2, 37, enable_events(true, {})))) == 0);

    CHECK(equipment.post_event(2001));
    CHECK(sender.calls == 1);

    const auto& top = sender.last_body.elements();
    CHECK(top[1].to_u4().at(0) == 2001u);

    const auto& reports = top[2].elements();
    CHECK(reports.size() == 1);

    const auto& entry = reports[0].elements();
    CHECK(entry[0].to_u4().at(0) == 1u);      // RPTID

    const auto& values = entry[1].elements();
    CHECK(values.size() == 2);
    CHECK(values[0].to_u4().at(0) == 0u);     // SVID 1 WaferCount
    CHECK(values[1].ascii() == "NONE");       // SVID 2 LastResult
}

TEST_CASE(unknown_vid_contributes_an_empty_value) {
    Dispatcher dispatcher;
    Equipment equipment(dispatcher);

    FakeSender sender;
    equipment.set_sender(&sender);

    dispatcher.dispatch(primary(2, 33, define_report(1, {1, 4242})));
    dispatcher.dispatch(primary(2, 35, link_event(2001, {1})));
    dispatcher.dispatch(primary(2, 37, enable_events(true, {})));

    CHECK(equipment.post_event(2001));

    const auto& values = sender.last_body.elements()[2].elements()[0].elements()[1].elements();
    CHECK(values.size() == 2);
    CHECK(values[1].ascii().empty());
}

TEST_CASE(event_with_no_linked_reports_still_sends) {
    Dispatcher dispatcher;
    Equipment equipment(dispatcher);

    FakeSender sender;
    equipment.set_sender(&sender);
    equipment.reports().enable_all(true);

    CHECK(equipment.post_event(9999));
    CHECK(sender.last_body.elements()[2].elements().empty());
}
