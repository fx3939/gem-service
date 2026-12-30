#pragma once
// SECS-II (SEMI E5) data item model.
//
// The wire format is a byte-oriented tagged encoding: one header byte carries
// the format code in the high 6 bits and the number of length bytes in the low
// 2 bits, followed by the big-endian length, followed by the payload.
//
//   +--------+-------- ... --------+------------- ... ------------+
//   | fmt|n  |      length         |          payload            |
//   +--------+-------- ... --------+------------- ... ------------+
//
// For List items the length is a *count of elements*, for everything else it is
// a *byte count*.

#include <cstdint>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace secs {

enum class Format : std::uint8_t {
    List    = 0x00,
    Binary  = 0x20,
    Boolean = 0x24,
    Ascii   = 0x40,
    I8      = 0x60,
    I1      = 0x64,
    I2      = 0x68,
    I4      = 0x6C,
    F8      = 0x80,
    F4      = 0x90,
    U8      = 0xA0,
    U1      = 0xA4,
    U2      = 0xA8,
    U4      = 0xAC,
};

class CodecError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

class Item {
public:
    using List = std::vector<Item>;

    Item() = default;

    /// A default-constructed Item is the "no data body" case (e.g. S1F1).
    bool valid() const noexcept { return valid_; }

    Format format() const;

    bool is_list() const noexcept { return valid_ && fmt_ == Format::List; }

    // ---- access -------------------------------------------------------
    const List& elements() const;
    List& elements();

    /// Raw payload bytes for non-list items.
    std::span<const std::uint8_t> bytes() const;

    std::string_view ascii() const;

    std::vector<std::uint8_t>  to_u1() const;
    std::vector<std::uint16_t> to_u2() const;
    std::vector<std::uint32_t> to_u4() const;

    // ---- builders -----------------------------------------------------
    static Item make_list(List items);
    static Item make_ascii(std::string text);
    static Item make_binary(std::vector<std::uint8_t> data);
    static Item make_boolean(std::vector<bool> values);
    static Item make_u1(std::vector<std::uint8_t> values);
    static Item make_u2(std::vector<std::uint16_t> values);
    static Item make_u4(std::vector<std::uint32_t> values);

    /// Build any non-list item straight from wire bytes. Used by the decoder so
    /// that formats without a dedicated builder still round-trip losslessly.
    static Item from_raw(Format fmt, std::vector<std::uint8_t> raw);

private:
    bool valid_ = false;
    Format fmt_ = Format::List;
    List list_;
    std::vector<std::uint8_t> raw_;
};

/// True when `fmt` is one of the format codes defined by SEMI E5.
bool is_known_format(Format fmt);

} // namespace secs
