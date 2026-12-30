#pragma once
// Small command-line parsing helpers shared by the executables.

#include <charconv>
#include <cstdint>
#include <optional>
#include <string_view>

namespace secs::util {

/// Parse a TCP port (1..65535). The whole string must be numeric.
inline std::optional<std::uint16_t> parse_port(std::string_view text) {
    if (text.empty()) return std::nullopt;

    unsigned long value = 0;
    const char* first = text.data();
    const char* last = first + text.size();

    const auto [ptr, ec] = std::from_chars(first, last, value);

    // trailing garbage or no digits
    if (ec != std::errc{} || ptr != last) return std::nullopt;

    // port 0 is not valid for the service port
    if (value == 0 || value > 65535) return std::nullopt;

    return static_cast<std::uint16_t>(value);
}

/// Parse an HSMS device id (Session ID): 1..65534. 0 and 0xFFFF are invalid.
inline std::optional<std::uint16_t> parse_session_id(std::string_view text) {
    if (text.empty()) return std::nullopt;

    unsigned long value = 0;
    const char* first = text.data();
    const char* last = first + text.size();

    const auto [ptr, ec] = std::from_chars(first, last, value);

    if (ec != std::errc{} || ptr != last) return std::nullopt;

    // 0 is not a device id; 0xFFFF belongs to control messages and S9 replies.
    if (value == 0 || value > 0xFFFE) return std::nullopt;

    return static_cast<std::uint16_t>(value);
}

} // namespace secs::util
