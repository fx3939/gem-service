#pragma once
// A GEM-capable piece of equipment: E30 state models plus the variable model,
// wired into a Dispatcher.

#include "codec/item.h"
#include "core/sender.h"
#include "core/dispatcher.h"
#include "core/message.h"
#include "gem/state.h"
#include "gem/alarm.h"
#include "gem/report.h"
#include "gem/variable.h"

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace secs::gem {

/// One entry of the S6F11 report list.
///
/// The caller supplies both the report id and the already-collected values, so
/// events can be raised before the S2F33/S2F35 report model exists. Once that
/// model lands this struct becomes an internal detail filled from the CEID
/// linkage tables.
struct ReportData {
    std::uint32_t rptid = 0;
    Item values; ///< <L[m] <V...>>; an invalid item is sent as an empty list.
};

class Equipment {
public:
    Equipment(Dispatcher& dispatcher, std::string model_number = "GEM-EQP",
              std::string software_version = "0.3.0", Sender* sender = nullptr);

    /// Wire the outbound channel. gem stays constructible (and testable) without
    /// one -- it just cannot push events until a sender is attached.
    void set_sender(Sender* sender) { sender_ = sender; }

    // ---- operator / UI side -------------------------------------------
    void enable_communications();
    void disable_communications();
    void on_communication_failure();

    void set_offline();
    void set_online_local();
    void set_online_remote();

    CommState comm_state() const { return comm_state_; }
    ControlState control_state() const { return control_state_; }

    VariableTable& variables() { return variables_; }
    const VariableTable& variables() const { return variables_; }

    ReportModel& reports() { return reports_; }
    const ReportModel& reports() const { return reports_; }

    AlarmModel& alarms() { return alarms_; }
    const AlarmModel& alarms() const { return alarms_; }

    /// Report an alarm transition: set it (`on` true) or clear it.
    ///
    /// The active state is recorded even when the alarm is disabled or nobody is
    /// listening -- only the S5F1 report is suppressed. Returns false when the
    /// alarm is unknown, disabled, or there is no session to carry it.
    bool post_alarm(std::uint32_t alid, bool on);

    /// Raise an S6F11 for `ceid`, collecting the values described by the report
    /// model the host configured through S2F33 / S2F35.
    ///
    /// Returns false when the host has not enabled this event (E30 starts with
    /// reporting disabled), when no sender is attached, or when the session
    /// cannot carry the message.
    bool post_event(std::uint32_t ceid);

    /// Raise an S6F11 with explicitly supplied reports, bypassing the model.
    ///
    /// The enable state is not consulted: this is the escape hatch for one-off
    /// events and for tests.
    bool post_event(std::uint32_t ceid, const std::vector<ReportData>& reports);

    // ---- remote commands (S2F41) --------------------------------------
    using CommandParams = std::vector<std::pair<std::string, std::string>>;

    /// Handles one remote command. Returning false answers HCACK=2 ("cannot do
    /// now"), which is how a command reports a state it refuses to act in.
    using CommandHandler = std::function<bool(const CommandParams& params)>;

    /// Register (or replace) the handler for `rcmd`. Command names are
    /// case-sensitive, matching what the host sends.
    void register_command(std::string rcmd, CommandHandler handler);

    std::size_t command_count() const { return commands_.size(); }

    const std::string& model_number() const { return model_number_; }
    const std::string& software_version() const { return software_version_; }

private:
    void register_handlers(Dispatcher& dispatcher);
    void seed_variables();
    void seed_alarms();

    Item on_are_you_there() const;
    Item on_establish_communications(const Item& body);
    Item on_request_offline();
    Item on_request_online();
    Item on_selected_status(const Item& body) const;
    Item on_status_namelist(const Item& body) const;
    Item on_date_time() const;

    Item on_define_report(const Item& body);      // S2F33 -> S2F34
    Item on_link_event_report(const Item& body);  // S2F35 -> S2F36
    Item on_enable_event(const Item& body);       // S2F37 -> S2F38
    Item on_host_command(const Item& body);       // S2F41 -> S2F42
    Item on_disable_alarm(const Item& body);      // S5F3  -> S5F4
    Item on_list_alarms(const Item& body);        // S5F5  -> S5F6
    Item on_equipment_constant(const Item& body);     // S2F13 -> S2F14
    Item on_new_equipment_constant(const Item& body); // S2F15 -> S2F16

    bool send_s6f11(std::uint32_t ceid, Item report_list);

    CommState comm_state_ = CommState::EnabledNotCommunicating;
    ControlState control_state_ = ControlState::Offline;

    std::string model_number_;
    std::string software_version_;
    VariableTable variables_;
    ReportModel reports_;
    AlarmModel alarms_;
    std::map<std::string, CommandHandler> commands_;
    Sender* sender_ = nullptr;
};

} // namespace secs::gem
