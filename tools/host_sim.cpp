// Minimal HSMS host simulator.
//
// Talks to gem-service the way a fab host would:
//   1. Select.req          -> expect Select.rsp
//   2. S1F1 (W)            -> expect S1F2
//   3. S1F3 carrying a U4  -> expect the service to decode and log the body
//
// Usage: host_sim [port]   (default 5001)

#include <winsock2.h>
#include <ws2tcpip.h>
#pragma comment(lib, "ws2_32.lib")

#include "codec/decoder.h"
#include "codec/encoder.h"
#include "transport/frame.h"
#include "util/parse.h"

#include <chrono>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

using namespace secs;
using namespace secs::hsms;

namespace {

SOCKET g_sock = INVALID_SOCKET;

bool send_all(const std::vector<std::uint8_t>& bytes) {
    std::size_t sent = 0;
    while (sent < bytes.size()) {
        const int n = ::send(g_sock, reinterpret_cast<const char*>(bytes.data() + sent),
                             static_cast<int>(bytes.size() - sent), 0);
        if (n <= 0) return false;
        sent += static_cast<std::size_t>(n);
    }
    return true;
}

bool recv_all(std::uint8_t* buf, std::size_t len) {
    std::size_t got = 0;
    while (got < len) {
        const int n = ::recv(g_sock, reinterpret_cast<char*>(buf + got),
                             static_cast<int>(len - got), 0);
        if (n <= 0) return false;
        got += static_cast<std::size_t>(n);
    }
    return true;
}

bool send_message(const Header& header, const std::vector<std::uint8_t>& body) {
    return send_all(build_frame(header, body));
}

bool recv_message(Header& header, std::vector<std::uint8_t>& body) {
    std::uint8_t lenbuf[kLengthSize];
    if (!recv_all(lenbuf, kLengthSize)) return false;

    const std::uint32_t len =
        (static_cast<std::uint32_t>(lenbuf[0]) << 24) |
        (static_cast<std::uint32_t>(lenbuf[1]) << 16) |
        (static_cast<std::uint32_t>(lenbuf[2]) << 8) |
        static_cast<std::uint32_t>(lenbuf[3]);

    if (len < kHeaderSize) return false;

    std::vector<std::uint8_t> buf(len);
    if (!recv_all(buf.data(), len)) return false;

    header = decode_header(buf.data());
    body.assign(buf.begin() + static_cast<std::ptrdiff_t>(kHeaderSize), buf.end());
    return true;
}

Header make_header(std::uint16_t session, std::uint8_t stream, std::uint8_t function,
                   bool wbit, SType stype, std::uint32_t system_bytes) {
    Header h;
    h.session_id = session;
    h.stream = stream;
    h.function = function;
    h.wbit = wbit;
    h.ptype = 0;
    h.stype = static_cast<std::uint8_t>(stype);
    h.system_bytes = system_bytes;
    return h;
}

} // namespace

int main(int argc, char** argv) {
    std::uint16_t port = 5001;
    if (argc > 1) {
        const auto parsed = util::parse_port(argv[1]);
        if (!parsed) {
            std::printf("host_sim: invalid port '%s' (expected 1..65535)\n", argv[1]);
            return 2;
        }
        port = *parsed;
    }

    WSADATA wsa{};
    if (::WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        std::printf("WSAStartup failed\n");
        return 1;
    }

    g_sock = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (g_sock == INVALID_SOCKET) {
        std::printf("socket() failed\n");
        ::WSACleanup();
        return 1;
    }

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    ::inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);

    if (::connect(g_sock, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == SOCKET_ERROR) {
        std::printf("connect() to 127.0.0.1:%u failed (is gem-service running?)\n", port);
        ::closesocket(g_sock);
        ::WSACleanup();
        return 1;
    }
    std::printf("connected to 127.0.0.1:%u\n\n", port);

    int failures = 0;
    Header hdr;
    std::vector<std::uint8_t> body;

    // ---- 1. Select.req -------------------------------------------------
    if (!send_message(make_header(0xFFFF, 0, 0, false, SType::SelectReq, 1), {})) {
        std::printf("  send Select.req failed\n");
        return 1;
    }
    if (!recv_message(hdr, body)) {
        std::printf("  no Select.rsp\n");
        return 1;
    }
    const bool select_ok = (hdr.stype == static_cast<std::uint8_t>(SType::SelectRsp));
    std::printf("  %-8s %s  (SType=%u, expect 2)\n",
                select_ok ? "ok" : "FAIL", "Select.req -> Select.rsp", hdr.stype);
    if (!select_ok) ++failures;

    // ---- helpers --------------------------------------------------------
    Header reply;
    std::vector<std::uint8_t> reply_body;

    auto round_trip = [&](std::uint8_t stream, std::uint8_t function,
                          const std::vector<std::uint8_t>& payload, std::uint32_t sys) {
        if (!send_message(make_header(1, stream, function, true, SType::Data, sys),
                          payload)) {
            std::printf("  send S%dF%d failed\n", stream, function);
            return false;
        }
        return recv_message(reply, reply_body);
    };

    auto check = [&](bool condition, const char* label) {
        std::printf("  %-8s %s\n", condition ? "ok" : "FAIL", label);
        if (!condition) ++failures;
    };

    // ---- 2. S1F1 -> S1F2 (MDLN / SOFTREV) ------------------------------
    if (!round_trip(1, 1, {}, 2)) {
        std::printf("  no S1F2\n");
        return 1;
    }
    {
        const Item item = decode_item(reply_body);
        check(reply.function == 2 && item.is_list() && item.elements().size() == 2,
              "S1F1 -> S1F2 (MDLN, SOFTREV)");
    }

    // ---- 3. S1F13 -> S1F14 (COMMACK = 0) -------------------------------
    {
        const Item host = Item::make_list({Item::make_ascii("HOST"),
                                           Item::make_ascii("1.0")});
        if (!round_trip(1, 13, encode_item(host), 3)) {
            std::printf("  no S1F14\n");
            return 1;
        }
        const Item item = decode_item(reply_body);
        const bool ok = reply.function == 14 && item.is_list() &&
                        item.elements().size() == 2 &&
                        !item.elements()[0].bytes().empty() &&
                        item.elements()[0].bytes().front() == 0;
        check(ok, "S1F13 -> S1F14 (COMMACK=0)");
    }

    // ---- 4. S1F3 with no ids -> all status variables -------------------
    {
        if (!round_trip(1, 3, {}, 4)) {
            std::printf("  no S1F4\n");
            return 1;
        }
        const Item item = decode_item(reply_body);
        check(reply.function == 4 && item.is_list() && item.elements().size() >= 4,
              "S1F3 (all) -> S1F4 (>= 4 SVs)");
    }

    // ---- 5. S1F3 [SVID 2] -> value -------------------------------------
    {
        const Item request = Item::make_list({Item::make_u4({2})});
        if (!round_trip(1, 3, encode_item(request), 5)) {
            std::printf("  no S1F4\n");
            return 1;
        }
        const Item item = decode_item(reply_body);
        check(item.is_list() && item.elements().size() == 1 &&
                  item.elements()[0].ascii() == "NONE",
              "S1F3 [SVID 2] -> \"NONE\"");
    }

    // ---- 6. S1F11 [SVID 1] -> namelist ---------------------------------
    {
        const Item request = Item::make_list({Item::make_u4({1})});
        if (!round_trip(1, 11, encode_item(request), 6)) {
            std::printf("  no S1F12\n");
            return 1;
        }
        const Item item = decode_item(reply_body);
        bool ok = reply.function == 12 && item.is_list() && item.elements().size() == 1;
        if (ok) {
            const auto& entry = item.elements()[0];
            ok = entry.is_list() && entry.elements().size() == 3 &&
                 entry.elements()[0].to_u4().front() == 1 &&
                 entry.elements()[1].ascii() == "WaferCount";
        }
        check(ok, "S1F11 [SVID 1] -> \"WaferCount\"");
    }

    // ---- 7. S1F17 -> S1F18 (ONLACK = 0) --------------------------------
    {
        if (!round_trip(1, 17, {}, 7)) {
            std::printf("  no S1F18\n");
            return 1;
        }
        const Item item = decode_item(reply_body);
        check(reply.function == 18 && !item.bytes().empty() &&
                  item.bytes().front() == 0,
              "S1F17 -> S1F18 (ONLACK=0)");
    }

    // ---- 8. S1F15 -> S1F16 (OFLACK = 0) --------------------------------
    {
        if (!round_trip(1, 15, {}, 8)) {
            std::printf("  no S1F16\n");
            return 1;
        }
        const Item item = decode_item(reply_body);
        check(reply.function == 16 && !item.bytes().empty() &&
                  item.bytes().front() == 0,
              "S1F15 -> S1F16 (OFLACK=0)");
    }

    // ---- 9. S2F17 -> S2F18 (16-char timestamp) -------------------------
    {
        if (!round_trip(2, 17, {}, 9)) {
            std::printf("  no S2F18\n");
            return 1;
        }
        const Item item = decode_item(reply_body);
        check(reply.function == 18 && item.format() == Format::Ascii &&
                  item.ascii().size() == 16,
              "S2F17 -> S2F18 (16-char time)");
    }

    // ---- 10. S2F33 -> S2F34 (define a report) --------------------------
    if (!round_trip(2, 33,
                    encode_item(Item::make_list({
                        Item::make_u4({0}),
                        Item::make_list({Item::make_list({
                            Item::make_u4({1}),
                            Item::make_list({Item::make_u4({1}), Item::make_u4({2})}),
                        })}),
                    })),
                    20)) {
        std::printf("  no S2F34\n");
        return 1;
    }
    {
        const Item ack = decode_item(reply_body);
        check(reply.function == 34 && !ack.bytes().empty() && ack.bytes().front() == 0,
              "S2F33 -> S2F34 (ACKC6=0)");
    }

    // ---- 11. S2F35 -> S2F36 (link the report to a CEID) ----------------
    if (!round_trip(2, 35,
                    encode_item(Item::make_list({
                        Item::make_u4({0}),
                        Item::make_list({Item::make_list({
                            Item::make_u4({2001}),
                            Item::make_list({Item::make_u4({1})}),
                        })}),
                    })),
                    21)) {
        std::printf("  no S2F36\n");
        return 1;
    }
    {
        const Item ack = decode_item(reply_body);
        check(reply.function == 36 && !ack.bytes().empty() && ack.bytes().front() == 0,
              "S2F35 -> S2F36 (ACKC6=0)");
    }

    // ---- 12. S2F37 -> S2F38 (enable event reporting) -------------------
    if (!round_trip(2, 37,
                    encode_item(Item::make_list({
                        Item::make_boolean({true}),
                        Item::make_list({}),
                    })),
                    22)) {
        std::printf("  no S2F38\n");
        return 1;
    }
    {
        const Item ack = decode_item(reply_body);
        check(reply.function == 38 && !ack.bytes().empty() && ack.bytes().front() == 0,
              "S2F37 -> S2F38 (ACKC6=0)");
    }

    // ---- 13. S2F41 TRIGGER -> S6F11 event + S2F42 acknowledgement ------
    if (!round_trip(2, 41,
                    encode_item(Item::make_list({
                        Item::make_ascii("TRIGGER"),
                        Item::make_list({Item::make_list({
                            Item::make_ascii("CEID"),
                            Item::make_ascii("2001"),
                        })}),
                    })),
                    23)) {
        std::printf("  no answer to S2F41\n");
        return 1;
    }
    {
        // The handler raises the event while the command is still being
        // dispatched, so S6F11 can reach the wire before S2F42. Read both and
        // classify instead of assuming an order.
        Item item_a = decode_item(reply_body);
        const std::uint8_t stream_a = reply.stream;
        const std::uint8_t fn_a = reply.function;

        if (!recv_message(reply, reply_body)) {
            std::printf("  only one message came back from S2F41\n");
            return 1;
        }
        Item item_b = decode_item(reply_body);
        const std::uint8_t stream_b = reply.stream;
        const std::uint8_t fn_b = reply.function;

        const bool a_is_ack = (stream_a == 2 && fn_a == 42);
        const Item& ack = a_is_ack ? item_a : item_b;
        const Item& ev = a_is_ack ? item_b : item_a;
        const std::uint8_t ev_stream = a_is_ack ? stream_b : stream_a;
        const std::uint8_t ev_fn = a_is_ack ? fn_b : fn_a;

        bool ok = ack.is_list() && !ack.elements().empty() &&
                  !ack.elements()[0].bytes().empty() &&
                  ack.elements()[0].bytes().front() == 0;
        check(ok, "S2F41 TRIGGER -> S2F42 (HCACK=0)");

        bool ev_ok = (ev_stream == 6 && ev_fn == 11 && ev.is_list() &&
                      ev.elements().size() == 3);
        if (ev_ok) {
            const auto& top = ev.elements();
            ev_ok = !top[1].to_u4().empty() && top[1].to_u4().at(0) == 2001u;
            const auto& reports = top[2].elements();
            ev_ok = ev_ok && reports.size() == 1;
            if (ev_ok) {
                const auto& values = reports[0].elements()[1].elements();
                ev_ok = values.size() == 2 && values[0].to_u4().at(0) == 0u &&
                        values[1].ascii() == "NONE";
            }
        }
        check(ev_ok, "S6F11 carries report 1 (WaferCount, LastResult)");
    }

    // ---- 14. S2F41 ALARM -> S5F1 + S2F42 -------------------------------
    if (!round_trip(2, 41,
                    encode_item(Item::make_list({
                        Item::make_ascii("ALARM"),
                        Item::make_list({Item::make_list({
                            Item::make_ascii("ALID"),
                            Item::make_ascii("1003"),
                        })}),
                    })),
                    24)) {
        std::printf("  no answer to S2F41 ALARM\n");
        return 1;
    }
    {
        // Same ordering caveat as the event: the alarm is pushed while the
        // command is still being dispatched, so classify rather than assume.
        const Item item_a = decode_item(reply_body);
        const std::uint8_t stream_a = reply.stream;
        const std::uint8_t fn_a = reply.function;

        if (!recv_message(reply, reply_body)) {
            std::printf("  only one message came back from S2F41 ALARM\n");
            return 1;
        }
        const Item item_b = decode_item(reply_body);
        const std::uint8_t stream_b = reply.stream;
        const std::uint8_t fn_b = reply.function;

        const bool a_is_ack = (stream_a == 2 && fn_a == 42);
        const Item& ack = a_is_ack ? item_a : item_b;
        const Item& alarm = a_is_ack ? item_b : item_a;
        const std::uint8_t alarm_stream = a_is_ack ? stream_b : stream_a;
        const std::uint8_t alarm_fn = a_is_ack ? fn_b : fn_a;

        check(ack.is_list() && !ack.elements().empty() &&
                  !ack.elements()[0].bytes().empty() &&
                  ack.elements()[0].bytes().front() == 0,
              "S2F41 ALARM -> S2F42 (HCACK=0)");

        bool ok = (alarm_stream == 5 && alarm_fn == 1 && alarm.is_list() &&
                   alarm.elements().size() == 3);
        if (ok) {
            const auto& top = alarm.elements();
            const auto alcd = top[0].bytes();
            ok = alcd.size() == 1 && (alcd.front() & 0x80) != 0 &&
                 !top[1].to_u4().empty() && top[1].to_u4().at(0) == 1003u &&
                 top[2].ascii() == "Camera offline";
        }
        check(ok, "S5F1 alarm 1003 set (ALCD bit7 + text)");
    }

    // ---- 15. S5F5 -> S5F6 (the alarm is still in state) ----------------
    if (!round_trip(5, 5, encode_item(Item::make_list({Item::make_u4({})})), 25)) {
        std::printf("  no S5F6\n");
        return 1;
    }
    {
        const Item listed = decode_item(reply_body);
        bool ok = reply.function == 6 && listed.is_list() && listed.elements().size() == 1;
        if (ok) {
            const auto& entry = listed.elements()[0].elements();
            ok = entry.size() == 3 && !entry[0].to_u4().empty() &&
                 entry[0].to_u4().at(0) == 1003u && entry[2].ascii() == "Camera offline";
        }
        check(ok, "S5F5 -> S5F6 (alarm 1003 in state)");
    }

    // ---- 16. S5F3 -> S5F4 (disable alarm sending) ----------------------
    if (!round_trip(5, 3,
                    encode_item(Item::make_list({
                        Item::make_boolean({false}),
                        Item::make_list({}),
                    })),
                    26)) {
        std::printf("  no S5F4\n");
        return 1;
    }
    {
        const Item ack = decode_item(reply_body);
        check(reply.function == 4 && !ack.bytes().empty() && ack.bytes().front() == 0,
              "S5F3 -> S5F4 (ACKC5=0)");
    }

    // ---- 17. S2F13 -> S2F14 (read equipment constant 1001) -------------
    if (!round_trip(2, 13, encode_item(Item::make_list({Item::make_u4({1001})})), 27)) {
        std::printf("  no S2F14\n");
        return 1;
    }
    {
        const Item data = decode_item(reply_body);
        bool ok = reply.function == 14 && data.is_list() && data.elements().size() == 1 &&
                  data.elements()[0].format() == Format::U4 &&
                  data.elements()[0].to_u4().at(0) == 1000u;
        check(ok, "S2F13 -> S2F14 (ECID 1001 = 1000)");
    }

    // ---- 18. S2F15 -> S2F16 (write equipment constant 1001) ------------
    if (!round_trip(2, 15,
                    encode_item(Item::make_list({Item::make_list({
                        Item::make_u4({1001}),
                        Item::make_u4({500}),
                    })})),
                    28)) {
        std::printf("  no S2F16\n");
        return 1;
    }
    {
        const Item ack = decode_item(reply_body);
        check(reply.function == 16 && !ack.bytes().empty() && ack.bytes().front() == 0,
              "S2F15 -> S2F16 (EAC=0)");
    }

    // ---- 19. S2F13 again, the write must be visible --------------------
    if (!round_trip(2, 13, encode_item(Item::make_list({Item::make_u4({1001})})), 29)) {
        std::printf("  no S2F14 after write\n");
        return 1;
    }
    {
        const Item data = decode_item(reply_body);
        bool ok = reply.function == 14 && data.elements().size() == 1 &&
                  data.elements()[0].to_u4().at(0) == 500u;
        check(ok, "S2F13 reads back 500 (write took effect)");
    }

    // ---- 20..22. S9 error paths ----------------------------------------
    auto expect_error = [&](std::uint8_t stream, std::uint8_t function,
                            const std::vector<std::uint8_t>& payload,
                            std::uint8_t expect_fn, std::uint32_t sys,
                            const char* label) {
        if (!round_trip(stream, function, payload, sys)) {
            std::printf("  %-8s %s  (no reply)\n", "FAIL", label);
            ++failures;
            return;
        }
        const bool ok = reply.stream == 9 && reply.function == expect_fn &&
                        reply.system_bytes == sys;
        std::printf("  %-8s %-32s S9F%d\n", ok ? "ok" : "FAIL", label,
                    reply.function);
        if (!ok) ++failures;
    };

    expect_error(1, 99, {}, 5, 10, "unknown function -> S9F5");
    expect_error(7, 1, {}, 3, 11, "unknown stream -> S9F3");

    // ASCII header claims 5 bytes but only one follows.
    const std::vector<std::uint8_t> malformed{0x41, 0x05, 'A'};
    expect_error(1, 3, malformed, 7, 12, "malformed body -> S9F7");

    ::shutdown(g_sock, SD_BOTH);
    ::closesocket(g_sock);
    ::WSACleanup();

    std::printf("\n%d failure(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
