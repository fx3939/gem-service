#include "gem/equipment.h"

#include <chrono>
#include <cstdio>
#include <ctime>
#include <utility>
#include <vector>

namespace secs::gem {
namespace {

/// S1F3 / S1F11 bodies are <L[n] <U4 SVID>>. Be tolerant: skip entries we
/// cannot read, and accept the single-element-list wrapping some hosts use.
std::vector<std::uint32_t> parse_vid_list(const Item& body) {
    std::vector<std::uint32_t> ids;
    if (!body.valid() || !body.is_list()) return ids;

    for (const auto& element : body.elements()) {
        try {
            for (auto id : element.to_u4()) ids.push_back(id);
            continue;
        } catch (const CodecError&) {
            // Not a bare U4; try the wrapped form below.
        }

        if (element.is_list() && element.elements().size() == 1) {
            try {
                for (auto id : element.elements().front().to_u4()) ids.push_back(id);
            } catch (const CodecError&) {
                // Unreadable entry: ignore it.
            }
        }
    }
    return ids;
}

} // namespace

Equipment::Equipment(Dispatcher& dispatcher, std::string model_number,
                     std::string software_version, Sender* sender)
    : model_number_(std::move(model_number)),
      software_version_(std::move(software_version)),
      sender_(sender) {
    seed_variables();
    seed_alarms();
    register_handlers(dispatcher);
}

bool Equipment::post_event(std::uint32_t ceid) {
    if (!reports_.enabled(ceid)) return false;
    return send_s6f11(ceid, reports_.collect(ceid, variables_));
}

bool Equipment::post_event(std::uint32_t ceid, const std::vector<ReportData>& reports) {
    Item::List report_items;
    report_items.reserve(reports.size());
    for (const auto& report : reports) {
        report_items.push_back(Item::make_list({
            Item::make_u4({report.rptid}),
            report.values.valid() ? report.values : Item::make_list({}),
        }));
    }
    return send_s6f11(ceid, Item::make_list(std::move(report_items)));
}

bool Equipment::send_s6f11(std::uint32_t ceid, Item report_list) {
    if (sender_ == nullptr || !sender_->ready()) return false;

    // S6F11: <L[3] <U4 DATAID> <U4 CEID> <L[n] <L[2] <U4 RPTID> <L[m] <V...>>>>>
    const Item body = Item::make_list({
        Item::make_u4({0}), // DATAID: no multi-block event
        Item::make_u4({ceid}),
        std::move(report_list),
    });

    return sender_->send(6, 11, body);
}

// ---- S2F33 / S2F35 / S2F37 -------------------------------------------------

namespace {

/// ACKC6 for S2F34 / S2F36 / S2F38. 0 = accepted, non-zero = refused.
Item ack(std::uint8_t code) { return Item::make_binary({code}); }

/// Read a BOOLEAN-ish item. Hosts disagree on whether CEED is BOOLEAN, U1 or
/// Binary, so accept any 1-byte payload instead of insisting on one format.
bool item_to_bool(const Item& item) {
    const auto bytes = item.bytes();
    return !bytes.empty() && bytes.front() != 0;
}

/// Flatten the many shapes hosts use for a U4 list: a bare U4, a list of U4s, or
/// a list of one-element lists. Unreadable entries are skipped.
std::vector<std::uint32_t> u4_list(const Item& item) {
    std::vector<std::uint32_t> out;
    if (!item.valid()) return out;

    if (!item.is_list()) {
        try {
            for (auto value : item.to_u4()) out.push_back(value);
        } catch (const CodecError&) {
        }
        return out;
    }

    for (const auto& element : item.elements()) {
        try {
            for (auto value : element.to_u4()) out.push_back(value);
            continue;
        } catch (const CodecError&) {
        }
        if (element.is_list() && element.elements().size() == 1) {
            try {
                for (auto value : element.elements().front().to_u4()) out.push_back(value);
            } catch (const CodecError&) {
            }
        }
    }
    return out;
}

/// Read an <A> item. Sets `ok` false when the item carries another format.
std::string item_to_ascii(const Item& item, bool& ok) {
    try {
        const auto view = item.ascii();
        ok = true;
        return std::string(view);
    } catch (const CodecError&) {
        ok = false;
        return {};
    }
}

/// S2F42: <L[2] <B HCACK> <L[n] <L[2] <A CPNAME> <B CPACK>>>>>
Item s2f42(std::uint8_t hcack, Item::List cpacks) {
    return Item::make_list({
        Item::make_binary({hcack}),
        Item::make_list(std::move(cpacks)),
    });
}

std::uint32_t item_to_u4(const Item& item, bool& ok) {
    try {
        const auto values = item.to_u4();
        if (!values.empty()) {
            ok = true;
            return values.front();
        }
    } catch (const CodecError&) {
    }
    ok = false;
    return 0;
}

} // namespace

Item Equipment::on_define_report(const Item& body) {
    // S2F33: <L[2] <U4 DATAID> <L[n] <L[2] <U4 RPTID> <L[m] <U4 VID...>>>>>
    if (!body.is_list() || body.elements().size() < 2) return ack(1);

    const auto& entries = body.elements()[1];
    if (!entries.is_list()) return ack(1);

    // An empty list means "delete every report", per the convention hosts use.
    if (entries.elements().empty()) {
        reports_.clear_reports();
        std::printf("[gem] S2F33: all reports cleared\n");
        std::fflush(stdout);
        return ack(0);
    }

    for (const auto& entry : entries.elements()) {
        if (!entry.is_list() || entry.elements().size() < 2) return ack(1);

        bool ok = false;
        const std::uint32_t rptid = item_to_u4(entry.elements()[0], ok);
        if (!ok) return ack(1);

        auto vids = u4_list(entry.elements()[1]);
        reports_.define(rptid, std::move(vids));
    }

    std::printf("[gem] S2F33: %zu report(s) defined\n", reports_.report_count());
    std::fflush(stdout);
    return ack(0);
}

Item Equipment::on_link_event_report(const Item& body) {
    // S2F35: <L[2] <U4 DATAID> <L[n] <L[2] <U4 CEID> <L[m] <U4 RPTID...>>>>>
    if (!body.is_list() || body.elements().size() < 2) return ack(1);

    const auto& entries = body.elements()[1];
    if (!entries.is_list()) return ack(1);

    if (entries.elements().empty()) {
        reports_.clear_links();
        std::printf("[gem] S2F35: all event links cleared\n");
        std::fflush(stdout);
        return ack(0);
    }

    for (const auto& entry : entries.elements()) {
        if (!entry.is_list() || entry.elements().size() < 2) return ack(1);

        bool ok = false;
        const std::uint32_t ceid = item_to_u4(entry.elements()[0], ok);
        if (!ok) return ack(1);

        auto rptids = u4_list(entry.elements()[1]);
        reports_.link(ceid, std::move(rptids));
    }

    std::printf("[gem] S2F35: %zu event(s) linked\n", reports_.linked_event_count());
    std::fflush(stdout);
    return ack(0);
}

Item Equipment::on_enable_event(const Item& body) {
    // S2F37: <L[2] <BOOLEAN CEED> <L[n] <U4 CEID...>>>
    if (!body.is_list() || body.elements().size() < 2) return ack(1);

    const bool on = item_to_bool(body.elements()[0]);
    auto ceids = u4_list(body.elements()[1]);

    if (ceids.empty()) {
        reports_.enable_all(on);
        std::printf("[gem] S2F37: reporting %s for every event\n", on ? "enabled" : "disabled");
    } else {
        for (auto ceid : ceids) reports_.enable(ceid, on);
        std::printf("[gem] S2F37: reporting %s for %zu event(s)\n", on ? "enabled" : "disabled",
                    ceids.size());
    }
    std::fflush(stdout);
    return ack(0);
}

void Equipment::seed_variables() {
    // Placeholder equipment data; replace with real signals in M4.
    variables_.add({1, "WaferCount", "wafers", VarKind::Status, VarAccess::ReadOnly,
                    Item::make_u4({0})});
    variables_.add({2, "LastResult", "", VarKind::Status, VarAccess::ReadOnly,
                    Item::make_ascii("NONE")});
    variables_.add({3, "RecipeName", "", VarKind::Status, VarAccess::ReadOnly,
                    Item::make_ascii("DEFAULT")});
    variables_.add({4, "InspectionCount", "pcs", VarKind::Status,
                    VarAccess::ReadOnly, Item::make_u4({0})});
    variables_.add({1001, "MaxDefectCount", "pcs", VarKind::EquipmentConstant,
                    VarAccess::ReadWrite, Item::make_u4({1000})});
}

void Equipment::seed_alarms() {
    // Placeholder alarm catalogue, same status as the seeded variables: the ids
    // and texts will come from the machine once the signals are wired.
    alarms_.define(1001, "Wafer break", 1);
    alarms_.define(1002, "Tray empty", 2);
    alarms_.define(1003, "Camera offline", 4);
}

void Equipment::register_handlers(Dispatcher& dispatcher) {
    dispatcher.on(1, 1, [this](const Message&, Reply& reply) {
        reply.body = on_are_you_there();
    });

    dispatcher.on(1, 13, [this](const Message& msg, Reply& reply) {
        reply.body = on_establish_communications(msg.body);
    });

    dispatcher.on(1, 15, [this](const Message&, Reply& reply) {
        reply.body = on_request_offline();
    });

    dispatcher.on(1, 17, [this](const Message&, Reply& reply) {
        reply.body = on_request_online();
    });

    dispatcher.on(1, 3, [this](const Message& msg, Reply& reply) {
        reply.body = on_selected_status(msg.body);
    });

    dispatcher.on(1, 11, [this](const Message& msg, Reply& reply) {
        reply.body = on_status_namelist(msg.body);
    });

    dispatcher.on(2, 17, [this](const Message&, Reply& reply) {
        reply.body = on_date_time();
    });

    // ---- reports and event reporting ----------------------------------
    dispatcher.on(2, 33, [this](const Message& msg, Reply& reply) {
        reply.body = on_define_report(msg.body);
    });

    dispatcher.on(2, 35, [this](const Message& msg, Reply& reply) {
        reply.body = on_link_event_report(msg.body);
    });

    dispatcher.on(2, 37, [this](const Message& msg, Reply& reply) {
        reply.body = on_enable_event(msg.body);
    });

    // ---- remote commands ----------------------------------------------
    dispatcher.on(2, 41, [this](const Message& msg, Reply& reply) {
        reply.body = on_host_command(msg.body);
    });

    // ---- equipment constants -------------------------------------------
    dispatcher.on(2, 13, [this](const Message& msg, Reply& reply) {
        reply.body = on_equipment_constant(msg.body);
    });

    dispatcher.on(2, 15, [this](const Message& msg, Reply& reply) {
        reply.body = on_new_equipment_constant(msg.body);
    });

    // ---- alarms --------------------------------------------------------
    dispatcher.on(5, 3, [this](const Message& msg, Reply& reply) {
        reply.body = on_disable_alarm(msg.body);
    });

    dispatcher.on(5, 5, [this](const Message& msg, Reply& reply) {
        reply.body = on_list_alarms(msg.body);
    });
}

// ---------------------------------------------------------------- operator

void Equipment::enable_communications() {
    if (comm_state_ == CommState::Disabled) {
        comm_state_ = CommState::EnabledNotCommunicating;
        std::printf("[gem] communications enabled (%s)\n", to_string(comm_state_));
        std::fflush(stdout);
    }
}

void Equipment::disable_communications() {
    if (comm_state_ != CommState::Disabled) {
        comm_state_ = CommState::Disabled;
        std::printf("[gem] communications disabled\n");
        std::fflush(stdout);
    }
}

void Equipment::on_communication_failure() {
    if (comm_state_ == CommState::EnabledCommunicating) {
        comm_state_ = CommState::EnabledNotCommunicating;
        std::printf("[gem] communication failure -> %s\n", to_string(comm_state_));
        std::fflush(stdout);
    }
}

void Equipment::set_offline() {
    if (control_state_ != ControlState::Offline) {
        control_state_ = ControlState::Offline;
        std::printf("[gem] control state -> %s\n", to_string(control_state_));
        std::fflush(stdout);
    }
}

void Equipment::set_online_local() {
    if (control_state_ != ControlState::OnlineLocal) {
        control_state_ = ControlState::OnlineLocal;
        std::printf("[gem] control state -> %s\n", to_string(control_state_));
        std::fflush(stdout);
    }
}

void Equipment::set_online_remote() {
    if (control_state_ != ControlState::OnlineRemote) {
        control_state_ = ControlState::OnlineRemote;
        std::printf("[gem] control state -> %s\n", to_string(control_state_));
        std::fflush(stdout);
    }
}

// ---------------------------------------------------------------- handlers

Item Equipment::on_are_you_there() const {
    // S1F2: <L[2] <A MDLN> <A SOFTREV>>
    return Item::make_list({Item::make_ascii(model_number_),
                            Item::make_ascii(software_version_)});
}

Item Equipment::on_establish_communications(const Item& body) {
    (void)body; // <L[2] <A MDLN> <A SOFTREV>> from the host, not needed

    std::uint8_t commack = 0;
    if (comm_state_ == CommState::Disabled) {
        commack = static_cast<std::uint8_t>(CommAck::Denied);
        std::printf("[gem] S1F13 rejected: communications disabled\n");
    } else {
        comm_state_ = CommState::EnabledCommunicating;
        std::printf("[gem] S1F13 accepted -> %s\n", to_string(comm_state_));
    }
    std::fflush(stdout);

    // S1F14: <L[2] <B COMMACK> <L[2] <A MDLN> <A SOFTREV>>>
    return Item::make_list({
        Item::make_binary({commack}),
        Item::make_list({Item::make_ascii(model_number_),
                         Item::make_ascii(software_version_)}),
    });
}

Item Equipment::on_request_offline() {
    std::uint8_t oflack = 0;
    if (control_state_ == ControlState::Offline) {
        oflack = static_cast<std::uint8_t>(OfflineAck::AlreadyOffline);
    } else {
        control_state_ = ControlState::Offline;
        std::printf("[gem] S1F15 -> %s\n", to_string(control_state_));
        std::fflush(stdout);
        oflack = static_cast<std::uint8_t>(OfflineAck::Accepted);
    }
    return Item::make_binary({oflack});
}

Item Equipment::on_request_online() {
    std::uint8_t onlack = 0;
    if (control_state_ != ControlState::Offline) {
        onlack = static_cast<std::uint8_t>(OnlineAck::AlreadyOnline);
    } else {
        // A host request brings the tool On-line in Remote; switching to Local
        // is an operator action.
        control_state_ = ControlState::OnlineRemote;
        std::printf("[gem] S1F17 -> %s\n", to_string(control_state_));
        std::fflush(stdout);
        onlack = static_cast<std::uint8_t>(OnlineAck::Accepted);
    }
    return Item::make_binary({onlack});
}

Item Equipment::on_selected_status(const Item& body) const {
    const auto requested = parse_vid_list(body);

    Item::List values;
    if (requested.empty()) {
        for (const auto* variable : variables_.all(VarKind::Status))
            values.push_back(variable->value);
    } else {
        for (auto id : requested) {
            const auto* variable = variables_.find(id);
            if (variable == nullptr) {
                std::printf("[gem] S1F3: unknown SVID %u, returning empty value\n", id);
                std::fflush(stdout);
                values.push_back(Item::make_ascii(""));
                continue;
            }
            values.push_back(variable->value);
        }
    }
    return Item::make_list(std::move(values));
}

Item Equipment::on_status_namelist(const Item& body) const {
    const auto requested = parse_vid_list(body);

    Item::List entries;
    const auto emit = [&entries](const Variable& variable) {
        // S1F12 entry: <L[3] <U4 SVID> <A SVNAME> <A UNITS>>
        entries.push_back(Item::make_list({
            Item::make_u4({variable.id}),
            Item::make_ascii(variable.name),
            Item::make_ascii(variable.units),
        }));
    };

    if (requested.empty()) {
        for (const auto* variable : variables_.all(VarKind::Status)) emit(*variable);
    } else {
        for (auto id : requested) {
            if (const auto* variable = variables_.find(id)) emit(*variable);
        }
    }
    return Item::make_list(std::move(entries));
}

Item Equipment::on_date_time() const {
    const auto now = std::chrono::system_clock::now();
    const std::time_t seconds = std::chrono::system_clock::to_time_t(now);

    std::tm local{};
    localtime_s(&local, &seconds);

    const auto millis = std::chrono::duration_cast<std::chrono::milliseconds>(
                            now.time_since_epoch())
                            .count() %
                        1000;
    const int centiseconds = static_cast<int>(millis / 10);

    // S2F18 time format is A[12] or A[16]: YYYYMMDDhhmmss[cc]
    char buffer[32]{};
    std::snprintf(buffer, sizeof buffer, "%04d%02d%02d%02d%02d%02d%02d",
                  local.tm_year + 1900, local.tm_mon + 1, local.tm_mday, local.tm_hour,
                  local.tm_min, local.tm_sec, centiseconds);
    return Item::make_ascii(buffer);
}

void Equipment::register_command(std::string rcmd, CommandHandler handler) {
    commands_[std::move(rcmd)] = std::move(handler);
}

Item Equipment::on_host_command(const Item& body) {
    // S2F41: <L[2] <A RCMD> <L[n] <L[2] <A CPNAME> <A CPVAL>>>>>
    if (!body.is_list() || body.elements().size() < 2) return s2f42(3, {});

    bool ok = false;
    const std::string rcmd = item_to_ascii(body.elements()[0], ok);
    if (!ok || rcmd.empty()) return s2f42(3, {});

    CommandParams params;
    const auto& list = body.elements()[1];
    if (list.is_list()) {
        for (const auto& entry : list.elements()) {
            if (!entry.is_list() || entry.elements().size() < 2) return s2f42(3, {});

            bool name_ok = false;
            bool value_ok = false;
            std::string name = item_to_ascii(entry.elements()[0], name_ok);
            std::string value = item_to_ascii(entry.elements()[1], value_ok);
            if (!name_ok || !value_ok) return s2f42(3, {});

            params.emplace_back(std::move(name), std::move(value));
        }
    }

    const auto it = commands_.find(rcmd);
    if (it == commands_.end()) {
        std::printf("[gem] S2F41: unknown command '%s' -> HCACK=1\n", rcmd.c_str());
        std::fflush(stdout);
        return s2f42(1, {}); // HCACK 1: command does not exist
    }

    const bool accepted = it->second(params);
    std::printf("[gem] S2F41: '%s' with %zu parameter(s) -> HCACK=%d\n", rcmd.c_str(),
                params.size(), accepted ? 0 : 2);
    std::fflush(stdout);

    // 0 = accepted, 2 = exists but cannot be performed now.
    return s2f42(accepted ? 0 : 2, {});
}

// ---- alarms ---------------------------------------------------------------

bool Equipment::post_alarm(std::uint32_t alid, bool on) {
    const Alarm* alarm = alarms_.find(alid);
    if (alarm == nullptr) return false;

    // The condition itself changed, whether or not anyone hears about it.
    alarms_.set_active(alid, on);

    if (!alarms_.enabled(alid)) return false;
    if (sender_ == nullptr || !sender_->ready()) return false;

    // S5F1: <L[3] <B ALCD> <U4 ALID> <A ALTX>>
    const Item body = Item::make_list({
        Item::make_binary({alarms_.alcd(alid, on)}),
        Item::make_u4({alid}),
        Item::make_ascii(alarm->text),
    });

    std::printf("[gem] S5F1: ALID=%u %s\n", alid, on ? "set" : "cleared");
    std::fflush(stdout);
    return sender_->send(5, 1, body);
}

Item Equipment::on_disable_alarm(const Item& body) {
    // S5F3: <L[2] <B ALED> <L[n] <U4 ALID>>>
    if (!body.is_list() || body.elements().size() < 2) return ack(1);

    const bool on = item_to_bool(body.elements()[0]);
    const auto alids = u4_list(body.elements()[1]);

    if (alids.empty()) {
        alarms_.enable_all(on);
        std::printf("[gem] S5F3: alarm sending %s for every alarm\n", on ? "enabled" : "disabled");
    } else {
        for (auto alid : alids) alarms_.enable(alid, on);
        std::printf("[gem] S5F3: alarm sending %s for %zu alarm(s)\n",
                    on ? "enabled" : "disabled", alids.size());
    }
    std::fflush(stdout);
    return ack(0);
}

Item Equipment::on_list_alarms(const Item& body) {
    // S5F5: <L[n] <U4 ALID>>  -- an empty list asks for every alarm in state.
    const auto requested = u4_list(body);

    // S5F6: <L[n] <L[3] <U4 ALID> <B ALCD> <A ALTX>>>>
    Item::List entries;
    for (const Alarm* alarm : alarms_.active(requested)) {
        entries.push_back(Item::make_list({
            Item::make_u4({alarm->alid}),
            Item::make_binary({alarms_.alcd(alarm->alid, true)}),
            Item::make_ascii(alarm->text),
        }));
    }

    std::printf("[gem] S5F5: %zu alarm(s) in state\n", entries.size());
    std::fflush(stdout);
    return Item::make_list(std::move(entries));
}

// ---- equipment constants --------------------------------------------------

Item Equipment::on_equipment_constant(const Item& body) {
    // S2F13: <L[n] <U4 ECID>> -- an empty list asks for every constant we have.
    const auto ids = u4_list(body);

    // S2F14: <L[n] <V>> in the same order as the request, so the host can pair
    // them up positionally. An unknown ECID contributes an empty value rather
    // than being dropped, which would shift every later entry.
    Item::List values;
    if (ids.empty()) {
        for (const Variable* variable : variables_.all(VarKind::EquipmentConstant)) {
            values.push_back(variable->value);
        }
    } else {
        for (auto id : ids) {
            const Variable* variable = variables_.find(id);
            values.push_back(variable != nullptr ? variable->value : Item::make_ascii(""));
        }
    }
    return Item::make_list(std::move(values));
}

Item Equipment::on_new_equipment_constant(const Item& body) {
    // S2F15: <L[n] <L[2] <U4 ECID> <V>>>>
    // S2F16: <B EAC>   0 accepted, 1 malformed, 2 unknown ECID, 3 read-only
    if (!body.is_list()) return Item::make_binary({1});

    struct Update {
        Vid id;
        Item value;
    };

    std::vector<Update> updates;
    std::uint8_t eac = 0;

    for (const auto& entry : body.elements()) {
        if (!entry.is_list() || entry.elements().size() < 2) return Item::make_binary({1});

        bool ok = false;
        const Vid id = item_to_u4(entry.elements()[0], ok);
        if (!ok) return Item::make_binary({1});

        const Item& value = entry.elements()[1];
        if (!value.valid()) return Item::make_binary({1});

        const Variable* variable = variables_.find(id);
        if (variable == nullptr) {
            if (eac == 0) eac = 2; // no such constant
            continue;
        }
        if (variable->access != VarAccess::ReadWrite) {
            if (eac == 0) eac = 3; // exists but not host-writable
            continue;
        }
        if (variable->value.format() != value.format()) {
            // Accepted, but the host now gets a different format back from S1F3
            // for this id. Worth a line in the log rather than a silent change.
            std::printf("[gem] S2F15: ECID %u format %02X -> %02X (accepted)\n",
                        static_cast<unsigned>(id),
                        static_cast<unsigned>(variable->value.format()),
                        static_cast<unsigned>(value.format()));
            std::fflush(stdout);
        }
        updates.push_back({id, value});
    }

    // Reject wholesale: a partial apply would leave the equipment in a state the
    // host never asked for and cannot see.
    if (eac != 0) {
        std::printf("[gem] S2F15: rejected (EAC=%u), nothing applied\n", eac);
        std::fflush(stdout);
        return Item::make_binary({eac});
    }

    for (const auto& update : updates) variables_.assign(update.id, update.value);

    std::printf("[gem] S2F15: %zu constant(s) updated\n", updates.size());
    std::fflush(stdout);
    return Item::make_binary({0});
}

} // namespace secs::gem



