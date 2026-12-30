#pragma once
// Outbound channel for the GEM layer.
//
// The gem layer must be able to push primaries (S6F11 events, S5F1 alarms)
// without depending on the HSMS server. Keeping this a narrow interface is what
// lets gem be tested without a socket: tests supply a fake sender and inspect
// the bytes that would have gone out.

#include "codec/item.h"

#include <cstdint>

namespace secs {

class Sender {
public:
    virtual ~Sender() = default;

    /// Send a primary with no interest in the reply.
    ///
    /// The T3 transaction is still tracked by the transport, so a host that
    /// never acknowledges surfaces as S9F9 instead of vanishing silently.
    /// Returns false when the session cannot carry the message (not connected,
    /// or connected but not selected).
    virtual bool send(std::uint8_t stream, std::uint8_t function, const Item& body) = 0;

    /// True when a host is connected, selected, and able to receive.
    virtual bool ready() const = 0;
};

} // namespace secs
