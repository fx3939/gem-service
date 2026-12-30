#pragma once
// Primaries we have sent and are still waiting a reply for (governed by T3).

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <utility>

namespace secs {

class TransactionTable {
public:
    using ReplyCallback = std::function<void(std::uint32_t system_bytes)>;
    using TimeoutCallback = std::function<void(std::uint32_t system_bytes)>;

    using HeaderBytes = std::array<std::uint8_t, 10>;

    struct Entry {
        std::uint8_t stream = 0;
        std::uint8_t function = 0;
        HeaderBytes header_bytes{};
        std::uint64_t timer_id = 0;
        ReplyCallback on_reply;
        TimeoutCallback on_timeout;
    };

    /// Monotonic System Bytes; zero is never handed out.
    std::uint32_t allocate_system_bytes();

    void add(std::uint32_t system_bytes, Entry entry);

    /// Remove and hand back the entry for `system_bytes`.
    bool take(std::uint32_t system_bytes, Entry& out);

    bool erase(std::uint32_t system_bytes);

    std::size_t size() const { return entries_.size(); }
    void clear() { entries_.clear(); }

private:
    std::map<std::uint32_t, Entry> entries_;
    std::uint32_t next_ = 1;
};

} // namespace secs
