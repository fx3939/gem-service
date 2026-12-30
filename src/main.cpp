#ifndef NOMINMAX
#  define NOMINMAX
#endif
#include <winsock2.h> // before windows.h, or winsock.h gets pulled in first
#include <windows.h>

#include "gem/equipment.h"
#include "transport/server.h"
#include "util/parse.h"

#include <cstdio>
#include <string>
#include <exception>

using namespace secs;
using namespace secs::hsms;

namespace {

Server* g_server = nullptr;

/// Without this, Ctrl+C terminates the process immediately: whatever transaction
/// was in flight is abandoned and the socket closes without a Deselect. Winding
/// the loop down instead keeps shutdown orderly and gives us a line in the log
/// that says why it stopped.
BOOL WINAPI on_console_ctrl(DWORD type) {
    if (type == CTRL_C_EVENT || type == CTRL_BREAK_EVENT || type == CTRL_CLOSE_EVENT) {
        if (g_server != nullptr) g_server->stop();
        return TRUE; // handled: let run() return instead of being killed here
    }
    return FALSE;
}

} // namespace

int main(int argc, char** argv) {
    std::uint16_t port = 5000;
    if (argc > 1) {
        const auto parsed = util::parse_port(argv[1]);
        if (!parsed) {
            std::fprintf(stderr,
                         "gem-service: invalid port '%s' (expected 1..65535)\n",
                         argv[1]);
            return 2;
        }
        port = *parsed;
    }

    // HSMS Session ID for data messages. Defaults to 1, matching the value
    // Server::session_id_ has always used; pass a second argument when the host
    // is configured with a different device id, otherwise every inbound message
    // is answered with S9F1 and nothing works.
    std::uint16_t device_id = 1;
    if (argc > 2) {
        const auto parsed = util::parse_session_id(argv[2]);
        if (!parsed) {
            std::fprintf(stderr,
                         "gem-service: invalid device id '%s' (expected 1..65534)\n",
                         argv[2]);
            return 2;
        }
        device_id = *parsed;
    }

    try {
        Dispatcher dispatcher;

        // The server is built first so the equipment can be handed the outbound
        // channel. The dependency is one-way: gem only knows core::Sender, never
        // the concrete server, which keeps the GEM layer testable without a socket.
        Server server(port, dispatcher);
        server.set_session_id(device_id);

        // The equipment object owns the E30 state models and registers its
        // handlers, so main() stays a pure assembly step.
        gem::Equipment equipment(dispatcher);
        equipment.set_sender(&server);

        // A commissioning command: lets a host (or host_sim) raise an event on
        // demand, which is the only way to exercise S6F11 end to end until real
        // machine signals are wired in. Actual START/STOP handlers belong here
        // later -- registering them now would ack commands that do nothing.
        equipment.register_command(
            "TRIGGER", [&equipment](const gem::Equipment::CommandParams& params) {
                for (const auto& param : params) {
                    if (param.first != "CEID") continue;
                    try {
                        const auto ceid = static_cast<std::uint32_t>(std::stoul(param.second));
                        if (ceid == 0) return false;
                        return equipment.post_event(ceid);
                    } catch (...) {
                        return false;
                    }
                }
                return false;
            });

        // Alarm transitions over the command channel, for the same reason as
        // TRIGGER: it makes S5F1 observable before machine signals exist.
        equipment.register_command(
            "ALARM", [&equipment](const gem::Equipment::CommandParams& params) {
                std::uint32_t alid = 0;
                bool on = true;
                for (const auto& param : params) {
                    if (param.first == "ALID") {
                        try {
                            alid = static_cast<std::uint32_t>(std::stoul(param.second));
                        } catch (...) {
                            return false;
                        }
                    } else if (param.first == "STATE") {
                        on = (param.second != "OFF" && param.second != "0");
                    }
                }
                if (alid == 0) return false;
                return equipment.post_alarm(alid, on);
            });

        std::printf("gem-service: HSMS listening on 0.0.0.0:%u  device id=%u\n", port,
                    static_cast<unsigned>(device_id));
        std::printf("gem-service: MDLN=%s  SOFTREV=%s\n",
                    equipment.model_number().c_str(),
                    equipment.software_version().c_str());
        std::printf("gem-service: comm=%s  control=%s  variables=%zu\n",
                    gem::to_string(equipment.comm_state()),
                    gem::to_string(equipment.control_state()),
                    equipment.variables().size());
        std::fflush(stdout);

        g_server = &server;
        ::SetConsoleCtrlHandler(on_console_ctrl, TRUE);

        server.run();
        std::printf("gem-service: stopped\n");
    } catch (const std::exception& e) {
        std::fprintf(stderr, "gem-service: %s\n", e.what());
        return 1;
    }

    return 0;
}
