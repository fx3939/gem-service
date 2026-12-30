#include "codec/encoder.h"

namespace secs {
namespace {

constexpr std::size_t kMaxPayload = 0xFFFFFF; // 3-byte length field

void write_item(std::vector<std::uint8_t>& out, const Item& item) {
    if (!item.valid())
        throw CodecError("cannot encode an empty data body");

    const bool is_list = item.is_list();
    const std::size_t len = is_list ? item.elements().size() : item.bytes().size();

    if (len > kMaxPayload)
        throw CodecError("SECS-II item exceeds 3-byte length limit");

    std::uint8_t length_bytes = 1;
    if (len > 0xFFFF)      length_bytes = 3;
    else if (len > 0xFF)   length_bytes = 2;

    // Header byte: format code (low 2 bits already zero) | length-byte count.
    out.push_back(static_cast<std::uint8_t>(item.format()) | length_bytes);

    for (int i = length_bytes - 1; i >= 0; --i)
        out.push_back(static_cast<std::uint8_t>((len >> (i * 8)) & 0xFF));

    if (is_list) {
        for (const auto& child : item.elements())
            write_item(out, child);
    } else {
        auto raw = item.bytes();
        out.insert(out.end(), raw.begin(), raw.end());
    }
}

} // namespace

std::vector<std::uint8_t> encode_item(const Item& item) {
    std::vector<std::uint8_t> out;
    if (!item.valid()) return out; // empty body is legal (e.g. S1F1)
    write_item(out, item);
    return out;
}

} // namespace secs
