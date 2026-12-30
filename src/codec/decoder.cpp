#include "codec/decoder.h"

namespace secs {
namespace {

[[noreturn]] void truncated() { throw CodecError("truncated SECS-II item"); }

std::size_t read_length(std::span<const std::uint8_t> data, std::size_t& offset,
                        std::uint8_t count) {
    if (count < 1 || count > 3)
        throw CodecError("invalid SECS-II length-byte count");
    if (offset + count > data.size()) truncated();

    std::size_t len = 0;
    for (std::uint8_t i = 0; i < count; ++i)
        len = (len << 8) | data[offset++];
    return len;
}

Item read_item(std::span<const std::uint8_t> data, std::size_t& offset) {
    if (offset >= data.size()) truncated();

    const std::uint8_t head = data[offset++];
    const std::uint8_t length_bytes = static_cast<std::uint8_t>(head & 0x03);
    const auto fmt = static_cast<Format>(head & 0xFC);

    if (!is_known_format(fmt))
        throw CodecError("unknown SECS-II format code");

    const std::size_t len = read_length(data, offset, length_bytes);

    if (fmt == Format::List) {
        Item::List children;
        children.reserve(len);
        for (std::size_t i = 0; i < len; ++i)
            children.push_back(read_item(data, offset));
        return Item::make_list(std::move(children));
    }

    if (offset + len > data.size()) truncated();

    std::vector<std::uint8_t> raw(
        data.begin() + static_cast<std::ptrdiff_t>(offset),
        data.begin() + static_cast<std::ptrdiff_t>(offset + len));
    offset += len;

    return Item::from_raw(fmt, std::move(raw));
}

} // namespace

Item decode_item(std::span<const std::uint8_t> data, std::size_t& offset) {
    return read_item(data, offset);
}

Item decode_item(std::span<const std::uint8_t> data) {
    if (data.empty()) return {};
    std::size_t offset = 0;
    Item item = read_item(data, offset);
    if (offset != data.size())
        throw CodecError("trailing bytes after SECS-II item");
    return item;
}

} // namespace secs
