#pragma once
// Small command-line parsing helpers shared by the executables.

#include <charconv>
#include <cstdint>
#include <optional>
#include <string_view>

namespace secs::util {

/// Parse a TCP port from a command-line argument.
///
/// Returns nullopt unless the *entire* string is a decimal number in
/// [1, 65535]. Rejecting rather than clamping matters: silently turning
/// "70000" into 4464 would leave the service listening on a port nobody
/// expects.
inline std::optional<std::uint16_t> parse_port(std::string_view text) {
    if (text.empty()) return std::nullopt;

    unsigned long value = 0;
    const char* first = text.data();
    const char* last = first + text.size();

    const auto [ptr, ec] = std::from_chars(first, last, value);

    // Trailing garbage ("5000x") or no digits at all ("abc") both land here.
    if (ec != std::errc{} || ptr != last) return std::nullopt;

    // Port 0 means "let the OS pick", which is useless for a host-facing
    // service, so treat it as invalid input.
    if (value == 0 || value > 65535) return std::nullopt;

    return static_cast<std::uint16_t>(value);
}

/// Parse an HSMS device id (the Session ID field carried by data messages).
///
/// Valid ids are [1, 65534]. Zero is not a usable device id, and 0xFFFF is
/// reserved by SEMI E37 for control messages and S9 replies, so both are
/// rejected rather than silently producing a session that can never match.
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
