#pragma once
// Outbound channel for the GEM layer: S6F11 events and S5F1 alarms.
// Implemented by hsms::Server; tests use a fake.

#include "codec/item.h"

#include <cstdint>

namespace secs {

class Sender {
public:
    virtual ~Sender() = default;

    /// Send a primary, no reply callback. T3 is still tracked by the transport.
    /// Returns false if the session is not ready (not connected or not selected).
    virtual bool send(std::uint8_t stream, std::uint8_t function, const Item& body) = 0;

    /// True when a host is connected, selected, and able to receive.
    virtual bool ready() const = 0;
};

} // namespace secs
