#include "core/transaction.h"

namespace secs {

std::uint32_t TransactionTable::allocate_system_bytes() {
    if (next_ == 0) next_ = 1; // never hand out 0
    const std::uint32_t id = next_++;
    if (next_ == 0) next_ = 1; // wrapped past 0xFFFFFFFF
    return id;
}

void TransactionTable::add(std::uint32_t system_bytes, Entry entry) {
    entries_[system_bytes] = std::move(entry);
}

bool TransactionTable::take(std::uint32_t system_bytes, Entry& out) {
    const auto it = entries_.find(system_bytes);
    if (it == entries_.end()) return false;

    out = std::move(it->second);
    entries_.erase(it);
    return true;
}

bool TransactionTable::erase(std::uint32_t system_bytes) {
    return entries_.erase(system_bytes) != 0;
}

} // namespace secs
