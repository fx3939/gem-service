#include "test.h"

#include "codec/decoder.h"
#include "codec/encoder.h"

#include <span>
#include <string>
#include <vector>

using namespace secs;

TEST_CASE(ascii_roundtrip) {
    const auto wire = encode_item(Item::make_ascii("HELLO"));
    CHECK(wire.size() == 2 + 5);
    CHECK(wire[0] == 0x41); // ASCII, 1 length byte
    CHECK(wire[1] == 5);

    const auto back = decode_item(wire);
    CHECK(back.valid());
    CHECK(back.format() == Format::Ascii);
    CHECK(back.ascii() == "HELLO");
}

TEST_CASE(list_of_u4_and_ascii) {
    const Item body = Item::make_list({
        Item::make_u4({1, 2, 0xDEADBEEF}),
        Item::make_ascii("X"),
    });

    const auto back = decode_item(encode_item(body));
    CHECK(back.is_list());
    CHECK(back.elements().size() == 2);

    const auto numbers = back.elements()[0].to_u4();
    CHECK(numbers.size() == 3);
    CHECK(numbers[0] == 1u);
    CHECK(numbers[2] == 0xDEADBEEFu);

    CHECK(back.elements()[1].ascii() == "X");
}

TEST_CASE(length_field_promotes_to_two_bytes) {
    const std::string text(300, 'A');
    const auto wire = encode_item(Item::make_ascii(text));

    CHECK(wire[0] == 0x42); // ASCII | 2 length bytes
    CHECK(wire[1] == 0x01);
    CHECK(wire[2] == 0x2C); // 300

    CHECK(decode_item(wire).ascii().size() == 300);
}

TEST_CASE(nested_list) {
    const Item body = Item::make_list({
        Item::make_list({
            Item::make_u2({7}),
        }),
    });

    const auto back = decode_item(encode_item(body));
    CHECK(back.is_list());
    CHECK(back.elements()[0].is_list());
    CHECK(back.elements()[0].elements()[0].to_u2()[0] == 7);
}

TEST_CASE(empty_body_is_invalid_item) {
    const auto item = decode_item(std::span<const std::uint8_t>{});
    CHECK(!item.valid());
    CHECK(encode_item(item).empty());
}

TEST_CASE(truncated_payload_throws) {
    const std::vector<std::uint8_t> wire{0x41, 0x05, 'A'};
    CHECK_THROWS(decode_item(wire));
}

TEST_CASE(trailing_bytes_throw) {
    std::vector<std::uint8_t> wire = encode_item(Item::make_ascii("AB"));
    wire.push_back(0x00);
    CHECK_THROWS(decode_item(wire));
}

TEST_CASE(single_u1_value) {
    const auto wire = encode_item(Item::make_u1({0x00}));
    CHECK(wire.size() == 3);
    CHECK(wire[0] == 0xA5); // U1 | 1 length byte
    CHECK(decode_item(wire).to_u1()[0] == 0x00);
}
