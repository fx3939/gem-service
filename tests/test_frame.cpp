#include "test.h"

#include "transport/frame.h"

#include <vector>

using namespace secs::hsms;

TEST_CASE(header_roundtrip) {
    Header h;
    h.session_id = 1;
    h.wbit = true;
    h.stream = 6;
    h.function = 11;
    h.stype = 0;
    h.system_bytes = 0x12345678;

    const auto bytes = encode_header(h);
    CHECK(bytes[0] == 0x00);
    CHECK(bytes[1] == 0x01);
    CHECK(bytes[2] == 0x86); // W-bit + stream 6
    CHECK(bytes[3] == 11);
    CHECK(bytes[4] == 0);
    CHECK(bytes[5] == 0);
    CHECK(bytes[6] == 0x12);
    CHECK(bytes[9] == 0x78);

    const Header back = decode_header(bytes.data());
    CHECK(back.session_id == 1);
    CHECK(back.wbit);
    CHECK(back.stream == 6);
    CHECK(back.function == 11);
    CHECK(back.system_bytes == 0x12345678u);
}

TEST_CASE(frame_length_prefix_without_body) {
    Header h;
    h.stream = 1;
    h.function = 1;
    h.wbit = true;
    h.system_bytes = 42;

    const auto frame = build_frame(h, {});
    CHECK(frame.size() == 14);
    CHECK(frame[0] == 0);
    CHECK(frame[1] == 0);
    CHECK(frame[2] == 0);
    CHECK(frame[3] == 10); // header only

    const Header back = decode_header(frame.data() + 4);
    CHECK(back.stream == 1);
    CHECK(back.function == 1);
    CHECK(back.wbit);
    CHECK(back.system_bytes == 42u);
}

TEST_CASE(frame_length_prefix_with_body) {
    Header h;
    h.stream = 2;
    h.function = 41;
    h.wbit = true;
    h.system_bytes = 7;

    const std::vector<std::uint8_t> body{0x41, 0x01, 'A'};
    const auto frame = build_frame(h, body);

    CHECK(frame.size() == 4 + 10 + 3);
    CHECK(frame[3] == 13);
}

TEST_CASE(control_message_uses_ffff_session) {
    Header h;
    h.session_id = 0xFFFF;
    h.stype = static_cast<std::uint8_t>(SType::SelectRsp);
    h.system_bytes = 3;

    const auto bytes = encode_header(h);
    CHECK(bytes[0] == 0xFF);
    CHECK(bytes[1] == 0xFF);
    CHECK(bytes[5] == 2);
}
