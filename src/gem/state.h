#pragma once
// SEMI E30 state model values and reply codes.

#include <cstdint>

namespace secs::gem {

/// Communication state model.
///
///   Disabled  <-->  Enabled (Not Communicating <--> Communicating)
///
/// The equipment only enters Communicating after accepting an S1F13.
enum class CommState {
    Disabled,
    EnabledNotCommunicating,
    EnabledCommunicating,
};

/// Control state model.
///
///   Off-line  <-->  On-line (Local <--> Remote)
///
/// Local/Remote is operator-controlled (a key switch on real tools); the host
/// can only request On-line / Off-line via S1F15 / S1F17.
enum class ControlState {
    Offline,
    OnlineLocal,
    OnlineRemote,
};

inline const char* to_string(CommState state) {
    switch (state) {
    case CommState::Disabled:               return "Disabled";
    case CommState::EnabledNotCommunicating: return "Enabled/NotCommunicating";
    case CommState::EnabledCommunicating:   return "Enabled/Communicating";
    }
    return "?";
}

inline const char* to_string(ControlState state) {
    switch (state) {
    case ControlState::Offline:      return "Off-line";
    case ControlState::OnlineLocal:  return "On-line/Local";
    case ControlState::OnlineRemote: return "On-line/Remote";
    }
    return "?";
}

/// S1F14 COMMACK.
enum class CommAck : std::uint8_t {
    Accepted = 0,
    Denied = 1,
};

/// S1F16 OFLACK.
enum class OfflineAck : std::uint8_t {
    Accepted = 0,
    NotAccepted = 1,
    AlreadyOffline = 2,
};

/// S1F18 ONLACK.
enum class OnlineAck : std::uint8_t {
    Accepted = 0,
    NotAccepted = 1,
    AlreadyOnline = 2,
};

} // namespace secs::gem
