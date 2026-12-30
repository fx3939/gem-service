#pragma once
// Alarm model (SEMI E30 S5F1 / S5F3 / S5F5).
// ALCD bit 7 is set/clear, bits 0-6 the alarm category.

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace secs::gem {

struct Alarm {
    std::uint32_t alid = 0;
    std::string text;
    std::uint8_t category = 1; ///< ALCD bits 0-6; E30 uses 1..4, 0 means unused.
};

class AlarmModel {
public:
    /// Define or redefine an alarm. Category is clamped to 0..127.
    void define(std::uint32_t alid, std::string text, std::uint8_t category = 1);

    const Alarm* find(std::uint32_t alid) const;

    /// Every defined alarm, ascending by ALID.
    std::vector<const Alarm*> all() const;

    // ---- S5F3: enable / disable alarm *sending* ------------------------
    void enable_all(bool on);
    void enable(std::uint32_t alid, bool on);

    /// Alarms start out enabled. Unlike event reporting, E30 does not require the
    /// host to switch alarms on before the equipment may report them.
    bool enabled(std::uint32_t alid) const;

    // ---- active state --------------------------------------------------
    /// Record that the alarm condition is present (`on`) or has gone away.
    /// Tracking is independent of the enable state: a disabled alarm still
    /// changes state, it just is not reported.
    void set_active(std::uint32_t alid, bool on);
    bool is_active(std::uint32_t alid) const;

    /// ALCD for this transition: bit 7 set/clear, bits 0-6 the category.
    std::uint8_t alcd(std::uint32_t alid, bool on) const;

    /// Active alarms in ascending ALID order. A non-empty `ids` restricts the
    /// result to those alarms, which is what S5F5's request list means.
    std::vector<const Alarm*> active(const std::vector<std::uint32_t>& ids) const;

    std::size_t size() const { return alarms_.size(); }
    std::size_t active_count() const { return active_.size(); }

private:
    std::map<std::uint32_t, Alarm> alarms_;
    std::set<std::uint32_t> active_;
    std::set<std::uint32_t> enabled_;
    std::set<std::uint32_t> disabled_;
    bool all_enabled_ = true;
};

} // namespace secs::gem
