#include "gem/report.h"

#include <utility>

namespace secs::gem {

void ReportModel::define(std::uint32_t rptid, std::vector<Vid> vids) {
    if (vids.empty()) {
        reports_.erase(rptid);
        return;
    }
    reports_[rptid] = std::move(vids);
}

void ReportModel::clear_reports() {
    reports_.clear();
    links_.clear();
}

void ReportModel::link(std::uint32_t ceid, std::vector<std::uint32_t> rptids) {
    if (rptids.empty()) {
        links_.erase(ceid);
        return;
    }
    links_[ceid] = std::move(rptids);
}

void ReportModel::clear_links() {
    links_.clear();
}

void ReportModel::enable_all(bool on) {
    all_enabled_ = on;
    enabled_.clear();
    disabled_.clear();
}

void ReportModel::enable(std::uint32_t ceid, bool on) {
    if (on) {
        disabled_.erase(ceid);
        enabled_.insert(ceid);
    } else {
        enabled_.erase(ceid);
        disabled_.insert(ceid);
    }
}

bool ReportModel::enabled(std::uint32_t ceid) const {
    // A specific disable always wins over "enable all"; a specific enable always
    // wins over the default. Without both sets, toggling one CEID after enable_all
    // would have nowhere to record the exception.
    if (disabled_.count(ceid) != 0) return false;
    if (enabled_.count(ceid) != 0) return true;
    return all_enabled_;
}

const std::vector<Vid>* ReportModel::report(std::uint32_t rptid) const {
    const auto it = reports_.find(rptid);
    return it == reports_.end() ? nullptr : &it->second;
}

const std::vector<std::uint32_t>* ReportModel::links(std::uint32_t ceid) const {
    const auto it = links_.find(ceid);
    return it == links_.end() ? nullptr : &it->second;
}

Item ReportModel::collect(std::uint32_t ceid, const VariableTable& vars) const {
    Item::List out;

    const auto* rptids = links(ceid);
    if (rptids == nullptr) return Item::make_list(std::move(out));

    out.reserve(rptids->size());
    for (auto rptid : *rptids) {
        Item::List values;
        if (const auto* vids = report(rptid)) {
            values.reserve(vids->size());
            for (auto vid : *vids) {
                const Variable* variable = vars.find(vid);
                values.push_back(variable != nullptr ? variable->value
                                                     : Item::make_ascii(""));
            }
        }
        out.push_back(Item::make_list({
            Item::make_u4({rptid}),
            Item::make_list(std::move(values)),
        }));
    }
    return Item::make_list(std::move(out));
}

} // namespace secs::gem
