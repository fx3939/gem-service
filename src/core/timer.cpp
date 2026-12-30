#include "core/timer.h"

#include <algorithm>

namespace secs {

TimerService::TimerId TimerService::schedule(std::chrono::milliseconds delay,
                                             Callback callback) {
    if (delay.count() < 0) delay = std::chrono::milliseconds::zero();

    const TimerId id = next_id_++;
    heap_.push_back(Entry{Clock::now() + delay, id, std::move(callback)});
    std::push_heap(heap_.begin(), heap_.end(), Later{});
    return id;
}

void TimerService::cancel(TimerId id) {
    if (id != 0) cancelled_.insert(id);
}

void TimerService::discard_cancelled() {
    while (!heap_.empty() && cancelled_.count(heap_.front().id) != 0) {
        std::pop_heap(heap_.begin(), heap_.end(), Later{});
        cancelled_.erase(heap_.back().id);
        heap_.pop_back();
    }
}

std::size_t TimerService::fire_expired() {
    discard_cancelled();

    const auto now = Clock::now();
    std::size_t fired = 0;

    while (!heap_.empty() && heap_.front().when <= now) {
        std::pop_heap(heap_.begin(), heap_.end(), Later{});
        Entry entry = std::move(heap_.back());
        heap_.pop_back();

        if (entry.callback) entry.callback();
        ++fired;

        // A fired callback may have scheduled or cancelled other timers.
        discard_cancelled();
    }

    return fired;
}

TimerService::Clock::duration TimerService::time_until_next() {
    discard_cancelled();
    if (heap_.empty()) return Clock::duration::max();

    const auto now = Clock::now();
    if (heap_.front().when <= now) return Clock::duration::zero();
    return heap_.front().when - now;
}

bool TimerService::empty() const {
    return heap_.empty();
}

} // namespace secs
