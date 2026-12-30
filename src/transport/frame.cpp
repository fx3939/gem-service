#include "transport/frame.h"

#include <cstring>

namespace secs::hsms {
namespace {

void put_u16(std::uint8_t* p, std::uint16_t v) {
    p[0] = static_cast<std::uint8_t>((v >> 8) & 0xFF);
    p[1] = static_cast<std::uint8_t>(v & 0xFF);
}

void put_u32(std::uint8_t* p, std::uint32_t v) {
    p[0] = static_cast<std::uint8_t>((v >> 24) & 0xFF);
    p[1] = static_cast<std::uint8_t>((v >> 16) & 0xFF);
    p[2] = static_cast<std::uint8_t>((v >> 8) & 0xFF);
    p[3] = static_cast<std::uint8_t>(v & 0xFF);
}

std::uint16_t get_u16(const std::uint8_t* p) {
    return static_cast<std::uint16_t>((static_cast<std::uint16_t>(p[0]) << 8) | p[1]);
}

std::uint32_t get_u32(const std::uint8_t* p) {
    return (static_cast<std::uint32_t>(p[0]) << 24) |
           (static_cast<std::uint32_t>(p[1]) << 16) |
           (static_cast<std::uint32_t>(p[2]) << 8) |
           static_cast<std::uint32_t>(p[3]);
}

} // namespace

std::array<std::uint8_t, kHeaderSize> encode_header(const Header& header) {
    std::array<std::uint8_t, kHeaderSize> out{};

    put_u16(out.data() + 0, header.session_id);

    // Header byte 2: W-bit in the top bit, stream number in the low 7 bits.
    out[2] = static_cast<std::uint8_t>(((header.wbit ? 1u : 0u) << 7) |
                                       (header.stream & 0x7F));
    out[3] = header.function;
    out[4] = header.ptype;
    out[5] = header.stype;

    put_u32(out.data() + 6, header.system_bytes);
    return out;
}

Header decode_header(const std::uint8_t* data) {
    Header h;
    h.session_id = get_u16(data + 0);
    h.wbit       = (data[2] & 0x80) != 0;
    h.stream     = static_cast<std::uint8_t>(data[2] & 0x7F);
    h.function   = data[3];
    h.ptype      = data[4];
    h.stype      = data[5];
    h.system_bytes = get_u32(data + 6);
    return h;
}

std::vector<std::uint8_t> build_frame(const Header& header,
                                      const std::vector<std::uint8_t>& body) {
    const std::uint32_t total =
        static_cast<std::uint32_t>(kHeaderSize + body.size());

    std::vector<std::uint8_t> frame(kLengthSize + total);
    put_u32(frame.data(), total);

    auto hdr = encode_header(header);
    std::memcpy(frame.data() + kLengthSize, hdr.data(), kHeaderSize);

    if (!body.empty())
        std::memcpy(frame.data() + kLengthSize + kHeaderSize, body.data(), body.size());

    return frame;
}

} // namespace secs::hsms
