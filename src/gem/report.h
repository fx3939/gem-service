#pragma once
// Report and event-linkage model (SEMI E30 S2F33 / S2F35 / S2F37).
//
// The host tells the equipment three things before events mean anything:
//   S2F33  what a report contains   -- a report id plus an ordered list of VIDs
//   S2F35  which reports an event carries -- links report ids to a CEID
//   S2F37  whether events may be sent at all
//
// Kept separate from Equipment so the bookkeeping can be unit tested without any
// transport or state-model machinery around it.

#include "codec/item.h"
#include "gem/variable.h"

#include <cstdint>
#include <map>
#include <set>
#include <vector>

namespace secs::gem {

class ReportModel {
public:
    // ---- S2F33 --------------------------------------------------------
    /// Replace the VIDs of `rptid`. An empty list deletes that single report,
    /// which is the convention hosts use to drop one definition.
    void define(std::uint32_t rptid, std::vector<Vid> vids);

    /// Drop every report and every CEID linkage (S2F33 with an empty list).
    void clear_reports();

    // ---- S2F35 --------------------------------------------------------
    /// Set the report list of `ceid`, replacing whatever it had. An empty list
    /// unlinks the event.
    void link(std::uint32_t ceid, std::vector<std::uint32_t> rptids);

    /// Drop every CEID linkage (S2F35 with an empty list).
    void clear_links();

    // ---- S2F37 --------------------------------------------------------
    void enable_all(bool on);
    void enable(std::uint32_t ceid, bool on);

    /// Events start out disabled, as E30 requires: the host has to enable them.
    bool enabled(std::uint32_t ceid) const;

    // ---- queries ------------------------------------------------------
    const std::vector<Vid>* report(std::uint32_t rptid) const;
    const std::vector<std::uint32_t>* links(std::uint32_t ceid) const;

    std::size_t report_count() const { return reports_.size(); }
    std::size_t linked_event_count() const { return links_.size(); }

    /// Build the `<L[n] <L[2] <U4 RPTID> <L[m] <V...>>>>` that S6F11 carries,
    /// pulling each value out of `vars`. Unknown VIDs contribute an empty string,
    /// matching how S1F3 answers a bad SVID rather than dropping the entry.
    Item collect(std::uint32_t ceid, const VariableTable& vars) const;

private:
    std::map<std::uint32_t, std::vector<Vid>> reports_;
    std::map<std::uint32_t, std::vector<std::uint32_t>> links_;
    std::set<std::uint32_t> enabled_;
    std::set<std::uint32_t> disabled_;
    bool all_enabled_ = false;
};

} // namespace secs::gem
