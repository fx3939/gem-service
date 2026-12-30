#pragma once
// Report / event-link model (SEMI E30 S2F33, S2F35, S2F37).
//   S2F33  report definition: RPTID + ordered VIDs
//   S2F35  link reports to a CEID
//   S2F37  enable / disable event reporting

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

    /// Build the S6F11 report list. Unknown VIDs yield an empty value, same as S1F3.
    Item collect(std::uint32_t ceid, const VariableTable& vars) const;

private:
    std::map<std::uint32_t, std::vector<Vid>> reports_;
    std::map<std::uint32_t, std::vector<std::uint32_t>> links_;
    std::set<std::uint32_t> enabled_;
    std::set<std::uint32_t> disabled_;
    bool all_enabled_ = false;
};

} // namespace secs::gem
