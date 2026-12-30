#pragma once
// Deadline scheduler backing the HSMS timers (T3/T5/T6/T7/T8).
//
// Single-threaded by design: the owner drives it from the same loop that
// handles I/O, so no locking is required.

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <unordered_set>
#include <vector>

namespace secs {

class TimerService {
public:
    using Clock = std::chrono::steady_clock;
    using TimerId = std::uint64_t;
    using Callback = std::function<void()>;

    /// Schedule `callback` to run `delay` from now. Returns a handle usable
    /// with cancel(); 0 is never returned.
    TimerId schedule(std::chrono::milliseconds delay, Callback callback);

    void cancel(TimerId id);

    /// Run every timer whose deadline has passed. Returns how many fired.
    std::size_t fire_expired();

    /// Time until the next live timer, or `Clock::duration::max()` when idle.
    Clock::duration time_until_next();

    bool empty() const;

    std::size_t pending() const { return heap_.size(); }

private:
    struct Entry {
        Clock::time_point when;
        TimerId id;
        Callback callback;
    };

    // std::push_heap builds a max-heap; this comparator makes the earliest
    // deadline float to the top instead.
    struct Later {
        bool operator()(const Entry& a, const Entry& b) const { return a.when > b.when; }
    };

    void discard_cancelled();

    std::vector<Entry> heap_;
    std::unordered_set<TimerId> cancelled_;
    TimerId next_id_ = 1;
};

} // namespace secs
