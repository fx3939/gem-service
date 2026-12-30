#include "gem/alarm.h"

#include <algorithm>
#include <utility>

namespace secs::gem {

void AlarmModel::define(std::uint32_t alid, std::string text, std::uint8_t category) {
    Alarm alarm;
    alarm.alid = alid;
    alarm.text = std::move(text);
    alarm.category = static_cast<std::uint8_t>(category & 0x7F);
    alarms_[alid] = std::move(alarm);
}

const Alarm* AlarmModel::find(std::uint32_t alid) const {
    const auto it = alarms_.find(alid);
    return it == alarms_.end() ? nullptr : &it->second;
}

std::vector<const Alarm*> AlarmModel::all() const {
    std::vector<const Alarm*> out;
    out.reserve(alarms_.size());
    for (const auto& entry : alarms_) out.push_back(&entry.second);
    return out;
}

void AlarmModel::enable_all(bool on) {
    all_enabled_ = on;
    enabled_.clear();
    disabled_.clear();
}

void AlarmModel::enable(std::uint32_t alid, bool on) {
    if (on) {
        disabled_.erase(alid);
        enabled_.insert(alid);
    } else {
        enabled_.erase(alid);
        disabled_.insert(alid);
    }
}

bool AlarmModel::enabled(std::uint32_t alid) const {
    // Same precedence as the event model: a specific toggle always beats the
    // "all" flag, in both directions.
    if (disabled_.count(alid) != 0) return false;
    if (enabled_.count(alid) != 0) return true;
    return all_enabled_;
}

void AlarmModel::set_active(std::uint32_t alid, bool on) {
    if (on) {
        active_.insert(alid);
    } else {
        active_.erase(alid);
    }
}

bool AlarmModel::is_active(std::uint32_t alid) const {
    return active_.count(alid) != 0;
}

std::uint8_t AlarmModel::alcd(std::uint32_t alid, bool on) const {
    const Alarm* alarm = find(alid);
    const std::uint8_t category = alarm != nullptr ? alarm->category : 0;
    return static_cast<std::uint8_t>((on ? 0x80u : 0x00u) | category);
}

std::vector<const Alarm*> AlarmModel::active(const std::vector<std::uint32_t>& ids) const {
    std::vector<const Alarm*> out;

    if (ids.empty()) {
        for (auto alid : active_) {
            if (const Alarm* alarm = find(alid)) out.push_back(alarm);
        }
        return out;
    }

    // Requested order is kept so the host can pair the reply with its request.
    for (auto alid : ids) {
        if (is_active(alid)) {
            if (const Alarm* alarm = find(alid)) out.push_back(alarm);
        }
    }
    return out;
}

} // namespace secs::gem
