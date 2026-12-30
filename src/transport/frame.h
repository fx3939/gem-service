#pragma once
// HSMS (SEMI E37) framing: a 4-byte big-endian message length followed by a
// 10-byte header and then the SECS-II body.

#include <array>
#include <cstdint>
#include <vector>

namespace secs::hsms {

constexpr std::size_t kHeaderSize = 10;
constexpr std::size_t kLengthSize = 4;

/// HSMS session types (header byte 5).
enum class SType : std::uint8_t {
    Data        = 0,
    SelectReq   = 1,
    SelectRsp   = 2,
    DeselectReq = 3,
    DeselectRsp = 4,
    LinktestReq = 5,
    LinktestRsp = 6,
    RejectReq   = 7,
    SeparateReq = 9,
};

struct Header {
    std::uint16_t session_id = 0;
    bool          wbit = false;
    std::uint8_t  stream = 0;
    std::uint8_t  function = 0;
    std::uint8_t  ptype = 0;
    std::uint8_t  stype = 0;
    std::uint32_t system_bytes = 0;

    bool is_data() const { return stype == static_cast<std::uint8_t>(SType::Data); }
};

std::array<std::uint8_t, kHeaderSize> encode_header(const Header& header);
Header decode_header(const std::uint8_t* data);

/// Assemble a complete frame: length prefix + header + body.
std::vector<std::uint8_t> build_frame(const Header& header,
                                      const std::vector<std::uint8_t>& body);

} // namespace secs::hsms
