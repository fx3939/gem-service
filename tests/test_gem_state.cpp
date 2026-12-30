#include "test.h"

#include "core/dispatcher.h"
#include "gem/equipment.h"

using namespace secs;
using namespace secs::gem;

TEST_CASE(comm_state_starts_enabled_not_communicating) {
    Dispatcher dispatcher;
    Equipment equipment(dispatcher);

    CHECK(equipment.comm_state() == CommState::EnabledNotCommunicating);
}

TEST_CASE(disable_then_enable_communications) {
    Dispatcher dispatcher;
    Equipment equipment(dispatcher);

    equipment.disable_communications();
    CHECK(equipment.comm_state() == CommState::Disabled);

    equipment.enable_communications();
    CHECK(equipment.comm_state() == CommState::EnabledNotCommunicating);
}

TEST_CASE(communication_failure_drops_back_to_not_communicating) {
    Dispatcher dispatcher;
    Equipment equipment(dispatcher);

    equipment.on_communication_failure(); // no-op while not communicating
    CHECK(equipment.comm_state() == CommState::EnabledNotCommunicating);
}

TEST_CASE(control_state_transitions) {
    Dispatcher dispatcher;
    Equipment equipment(dispatcher);

    CHECK(equipment.control_state() == ControlState::Offline);

    equipment.set_online_remote();
    CHECK(equipment.control_state() == ControlState::OnlineRemote);

    equipment.set_online_local();
    CHECK(equipment.control_state() == ControlState::OnlineLocal);

    equipment.set_offline();
    CHECK(equipment.control_state() == ControlState::Offline);
}

TEST_CASE(state_names_are_readable) {
    CHECK(std::string(to_string(CommState::Disabled)) == "Disabled");
    CHECK(std::string(to_string(ControlState::OnlineRemote)) == "On-line/Remote");
}

TEST_CASE(equipment_seeds_status_variables) {
    Dispatcher dispatcher;
    Equipment equipment(dispatcher);

    CHECK(equipment.variables().size() >= 4);
    CHECK(equipment.variables().all(VarKind::Status).size() >= 4);

    const Variable* last_result = equipment.variables().find(2);
    CHECK(last_result != nullptr);
    CHECK(last_result->name == "LastResult");
}
