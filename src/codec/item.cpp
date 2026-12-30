#include "codec/item.h"

namespace secs {
namespace {

[[noreturn]] void bad(const char* what) { throw CodecError(what); }

template <typename U>
std::vector<U> widen(std::span<const std::uint8_t> raw, std::uint8_t width,
                     const char* what) {
    if (width == 0 || raw.size() % width != 0) bad(what);
    std::vector<U> out;
    out.reserve(raw.size() / width);
    for (std::size_t i = 0; i < raw.size(); i += width) {
        U v{};
        for (std::uint8_t b = 0; b < width; ++b)
            v = static_cast<U>((v << 8) | raw[i + b]);
        out.push_back(v);
    }
    return out;
}

template <typename U>
std::vector<std::uint8_t> narrow(std::span<const U> values, std::uint8_t width) {
    std::vector<std::uint8_t> out;
    out.reserve(values.size() * width);
    for (U v : values) {
        for (int b = width - 1; b >= 0; --b)
            out.push_back(static_cast<std::uint8_t>((v >> (b * 8)) & 0xFF));
    }
    return out;
}

} // namespace

bool is_known_format(Format fmt) {
    switch (fmt) {
    case Format::List:
    case Format::Binary:
    case Format::Boolean:
    case Format::Ascii:
    case Format::I8:
    case Format::I1:
    case Format::I2:
    case Format::I4:
    case Format::F8:
    case Format::F4:
    case Format::U8:
    case Format::U1:
    case Format::U2:
    case Format::U4:
        return true;
    }
    return false;
}

Format Item::format() const {
    if (!valid_) bad("Item::format() called on empty item");
    return fmt_;
}

const Item::List& Item::elements() const {
    if (!is_list()) bad("Item::elements() called on non-list item");
    return list_;
}

Item::List& Item::elements() {
    if (!is_list()) bad("Item::elements() called on non-list item");
    return list_;
}

std::span<const std::uint8_t> Item::bytes() const {
    if (!valid_) bad("Item::bytes() called on empty item");
    if (fmt_ == Format::List) bad("Item::bytes() called on list item");
    return raw_;
}

std::string_view Item::ascii() const {
    if (!valid_ || fmt_ != Format::Ascii) bad("Item::ascii() called on non-ASCII item");
    return {reinterpret_cast<const char*>(raw_.data()), raw_.size()};
}

std::vector<std::uint8_t> Item::to_u1() const {
    if (!valid_ || fmt_ != Format::U1) bad("Item::to_u1() called on non-U1 item");
    return raw_;
}

std::vector<std::uint16_t> Item::to_u2() const {
    if (!valid_ || fmt_ != Format::U2) bad("Item::to_u2() called on non-U2 item");
    return widen<std::uint16_t>(raw_, 2, "U2 payload size is not a multiple of 2");
}

std::vector<std::uint32_t> Item::to_u4() const {
    if (!valid_ || fmt_ != Format::U4) bad("Item::to_u4() called on non-U4 item");
    return widen<std::uint32_t>(raw_, 4, "U4 payload size is not a multiple of 4");
}

Item Item::make_list(List items) {
    Item it;
    it.valid_ = true;
    it.fmt_ = Format::List;
    it.list_ = std::move(items);
    return it;
}

Item Item::make_ascii(std::string text) {
    Item it;
    it.valid_ = true;
    it.fmt_ = Format::Ascii;
    it.raw_.assign(text.begin(), text.end());
    return it;
}

Item Item::make_binary(std::vector<std::uint8_t> data) {
    Item it;
    it.valid_ = true;
    it.fmt_ = Format::Binary;
    it.raw_ = std::move(data);
    return it;
}

Item Item::make_boolean(std::vector<bool> values) {
    Item it;
    it.valid_ = true;
    it.fmt_ = Format::Boolean;
    it.raw_.reserve(values.size());
    for (bool v : values) it.raw_.push_back(v ? 1 : 0);
    return it;
}

Item Item::make_u1(std::vector<std::uint8_t> values) {
    Item it;
    it.valid_ = true;
    it.fmt_ = Format::U1;
    it.raw_ = std::move(values);
    return it;
}

Item Item::make_u2(std::vector<std::uint16_t> values) {
    Item it;
    it.valid_ = true;
    it.fmt_ = Format::U2;
    it.raw_ = narrow<std::uint16_t>(values, 2);
    return it;
}

Item Item::make_u4(std::vector<std::uint32_t> values) {
    Item it;
    it.valid_ = true;
    it.fmt_ = Format::U4;
    it.raw_ = narrow<std::uint32_t>(values, 4);
    return it;
}

Item Item::from_raw(Format fmt, std::vector<std::uint8_t> raw) {
    Item it;
    it.valid_ = true;
    it.fmt_ = fmt;
    it.raw_ = std::move(raw);
    return it;
}

} // namespace secs
