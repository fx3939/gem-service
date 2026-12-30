#pragma once
#include "codec/item.h"

#include <cstdint>
#include <span>

namespace secs {

/// Decode one data item starting at `offset`; `offset` is advanced past it.
Item decode_item(std::span<const std::uint8_t> data, std::size_t& offset);

/// Decode a complete body. Returns an invalid Item for an empty body.
Item decode_item(std::span<const std::uint8_t> data);

} // namespace secs
