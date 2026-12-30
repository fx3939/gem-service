#include "test.h"

#include "util/parse.h"

using secs::util::parse_port;

TEST_CASE(port_accepts_valid_values) {
    CHECK(parse_port("1").value() == 1);
    CHECK(parse_port("5000").value() == 5000);
    CHECK(parse_port("65535").value() == 65535);
}

TEST_CASE(port_rejects_out_of_range) {
    CHECK(!parse_port("0"));
    CHECK(!parse_port("65536"));
    CHECK(!parse_port("70000"));
    CHECK(!parse_port("999999999999999999999999"));
}

TEST_CASE(port_rejects_non_numeric) {
    CHECK(!parse_port(""));
    CHECK(!parse_port("abc"));
    CHECK(!parse_port("5000x"));
    CHECK(!parse_port(" 5000"));
    CHECK(!parse_port("50 00"));
    CHECK(!parse_port("-1"));
    CHECK(!parse_port("+5000"));
}

TEST_CASE(port_rejects_truncation_case) {
    // The bug this helper exists to prevent: atoi("70000") cast to uint16_t
    // silently becomes 4464.
    CHECK(!parse_port("70000"));
    CHECK(static_cast<std::uint16_t>(70000) == 4464);
}
