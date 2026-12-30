#include "test.h"

#include "core/timer.h"

#include <chrono>
#include <thread>
#include <vector>

using namespace secs;
using namespace std::chrono_literals;

TEST_CASE(timer_fires_in_deadline_order) {
    TimerService timers;
    std::vector<int> order;

    timers.schedule(40ms, [&] { order.push_back(3); });
    timers.schedule(10ms, [&] { order.push_back(1); });
    timers.schedule(25ms, [&] { order.push_back(2); });

    std::this_thread::sleep_for(55ms);

    CHECK(timers.fire_expired() == 3);
    CHECK(order.size() == 3);
    if (order.size() == 3) {
        CHECK(order[0] == 1);
        CHECK(order[1] == 2);
        CHECK(order[2] == 3);
    }
}

TEST_CASE(timer_cancel_suppresses_callback) {
    TimerService timers;
    bool fired = false;

    const auto id = timers.schedule(10ms, [&] { fired = true; });
    timers.cancel(id);

    std::this_thread::sleep_for(25ms);
    CHECK(timers.fire_expired() == 0);
    CHECK(!fired);
}

TEST_CASE(timer_zero_delay_is_immediately_due) {
    TimerService timers;
    bool fired = false;
    timers.schedule(0ms, [&] { fired = true; });

    CHECK(timers.fire_expired() == 1);
    CHECK(fired);
}

TEST_CASE(timer_fire_expired_is_idempotent) {
    TimerService timers;
    int count = 0;
    timers.schedule(0ms, [&] { ++count; });

    CHECK(timers.fire_expired() == 1);
    CHECK(timers.fire_expired() == 0);
    CHECK(count == 1);
}

TEST_CASE(timer_time_until_next_is_bounded_when_scheduled) {
    TimerService timers;
    timers.schedule(50ms, [] {});

    const auto remaining = timers.time_until_next();
    CHECK(remaining != TimerService::Clock::duration::max());
    CHECK(remaining <= 50ms);
}

TEST_CASE(timer_idle_service_reports_max_wait) {
    TimerService timers;
    CHECK(timers.time_until_next() == TimerService::Clock::duration::max());
    CHECK(timers.empty());
}

TEST_CASE(timer_callback_can_schedule_another) {
    TimerService timers;
    int count = 0;

    timers.schedule(0ms, [&] {
        ++count;
        timers.schedule(0ms, [&] { ++count; });
    });

    // The nested timer is due immediately but is created during firing.
    timers.fire_expired();
    CHECK(count >= 1);
    timers.fire_expired();
    CHECK(count == 2);
}
