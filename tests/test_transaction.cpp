#include "test.h"

#include "core/transaction.h"

#include <cstdint>

using namespace secs;

TEST_CASE(system_bytes_start_at_one_and_increase) {
    TransactionTable table;

    const std::uint32_t first = table.allocate_system_bytes();
    const std::uint32_t second = table.allocate_system_bytes();

    CHECK(first == 1);
    CHECK(first != 0);
    CHECK(second == first + 1);
}

TEST_CASE(take_returns_and_removes_entry) {
    TransactionTable table;

    TransactionTable::Entry entry;
    entry.stream = 6;
    entry.function = 11;
    table.add(5, entry);

    TransactionTable::Entry out;
    CHECK(table.take(5, out));
    CHECK(out.stream == 6);
    CHECK(out.function == 11);
    CHECK(table.size() == 0);
    CHECK(!table.take(5, out));
}

TEST_CASE(take_unknown_system_bytes_fails) {
    TransactionTable table;
    TransactionTable::Entry out;
    CHECK(!table.take(999, out));
}

TEST_CASE(erase_reports_whether_entry_existed) {
    TransactionTable table;

    TransactionTable::Entry entry;
    entry.stream = 1;
    table.add(42, entry);

    CHECK(table.erase(42));
    CHECK(!table.erase(42));
    CHECK(table.size() == 0);
}

TEST_CASE(clear_drops_everything) {
    TransactionTable table;

    TransactionTable::Entry entry;
    table.add(1, entry);
    table.add(2, entry);
    CHECK(table.size() == 2);

    table.clear();
    CHECK(table.size() == 0);
}
