#pragma once
// A decoded HSMS data message.
//
// The raw 10 header bytes are kept alongside the parsed fields because S9
// error replies have to echo the offending header back verbatim (MHEAD).

#include "codec/item.h"
#include "transport/frame.h"

#include <array>
#include <cstdint>

namespace secs {

struct Message {
    hsms::Header header;
    std::array<std::uint8_t, hsms::kHeaderSize> header_bytes{};
    Item body;

    std::uint8_t stream() const { return header.stream; }
    std::uint8_t function() const { return header.function; }
    bool wbit() const { return header.wbit; }
    std::uint32_t system_bytes() const { return header.system_bytes; }
    bool is_data() const { return header.is_data(); }
};

} // namespace secs
