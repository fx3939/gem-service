#pragma once
#include "codec/item.h"

#include <cstdint>
#include <vector>

namespace secs {

/// Serialise a data item (recursively) into SECS-II wire bytes.
std::vector<std::uint8_t> encode_item(const Item& item);

} // namespace secs
