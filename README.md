# gem-service

C++20 implementation of the HSMS / SECS-II / GEM stack for semiconductor
equipment. This repository currently covers milestones **M0 – M3**:

- **M0** — HSMS transport: framing, header encode/decode, single-session TCP
  server, Select / Deselect / Linktest / Separate handling, S1F1 -> S1F2.
- **M1** — SECS-II codec: all 14 E5 format codes, nested lists, 1/2/3 byte
  length fields, strict bounds checking.
- **M2** — message dispatcher, S9 error replies (S9F1/F3/F5/F7/F9), transaction
  table with T3 reply timeout, T7 not-selected timeout, and a select()-driven
  event loop that drives the timers without a second thread.
- **M3** — GEM core: E30 communication and control state models, SV/DV/EC
  variable table, and the S1 primary messages a host needs to attach to a tool.

- **M4** (in progress) — event and alarm reporting: the report model behind
  S2F33 / S2F35 / S2F37, S6F11 and S5F1 raised through a transport-independent
  `Sender` interface, S5F3 / S5F5 for alarm control, S2F13 / S2F15 for equipment
  constants, and S2F41 remote commands with a registration table.

No external dependencies: builds with a bare MSVC + CMake + Ninja install.

## Layout

```
src/
  transport/   HSMS (SEMI E37) framing and session server
  codec/       SECS-II (SEMI E5) item model, encoder, decoder
  core/        timer service, dispatcher, transaction table, Sender interface
  gem/         E30 state models, variable table, message handlers
  util/        command-line helpers
  main.cpp     gem-service host
tools/
  host_sim.cpp HSMS host simulator used for end-to-end checks
tests/         dependency-free test harness + unit tests
```

## Build (MSVC C++20 · CMake · Ninja)

Requirements: Visual Studio (Desktop development with C++), CMake and Ninja.
From an "x64 Native Tools Command Prompt for VS":

```bat
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
```

Or open the folder in Visual Studio (2022/2026) — it picks up `CMakeLists.txt`
automatically via its built-in CMake + Ninja integration. `build.bat` does the
same from the command line; `compile.bat` is a dependency-free fallback that
calls `cl.exe` directly. From a normal terminal you can point `VCVARS` at your
`vcvars64.bat` (see the top of `build.bat`).

## Run

```bat
gem-service.exe 5000            :: port 5000, device id 1 (default)
gem-service.exe 5000 7          :: port 5000, device id 7
```

Listens on the given port (default 5000). Control messages are answered
automatically, and the GEM handlers cover the S1 set a host needs to attach to
a tool. Any unimplemented primary gets the appropriate S9 error.

The optional second argument is the HSMS **device id** (the Session ID field
data messages carry), valid range 1..65534. It must match what the host is
configured with: inbound data messages whose Session ID is neither this value
nor 0xFFFF are dropped and answered with S9F1 instead of being processed.

### One command: `run.bat`

```bat
run.bat            :: port 5000
run.bat 5002       :: port 5002
```

Builds, starts the service, runs `host_sim` against it, stops the service, and
exits with `host_sim`'s status. Both sides are logged to files, so nothing ever
has to be copied out of a live console:

```
obj\run-server.log    every message the server saw and answered
obj\run-host.log      the host_sim checklist
```

### By hand

Start the service and run the bundled host simulator against it from a second
terminal:

```bat
obj\gem-service.exe 5000
obj\host_sim.exe 5000
```

### Console notes

Selecting text in a Windows console pauses the process (QuickEdit), and pressing
Ctrl+C to "copy" sends a break instead — which used to kill the service outright
and look like a crash. Two changes make that harmless now:

- a `SetConsoleCtrlHandler` in `main.cpp` winds the loop down through
  `Server::stop()` instead of dying, so Ctrl+C prints `gem-service: stopped`;
- `Server::run()` retries `select()` on `WSAEINTR` instead of treating it as a
  fatal socket error, which previously broke the loop silently.

To copy output, either read the log files above, or use Ctrl+Insert rather than
Ctrl+C.

`host_sim` walks the full M0–M4 surface:

```
Select.req              -> Select.rsp
S1F1                    -> S1F2   (MDLN, SOFTREV)
S1F13                   -> S1F14  (COMMACK=0, communications established)
S1F3 (no ids)           -> S1F4   (every status variable)
S1F3 [SVID 2]           -> S1F4   (single value)
S1F11 [SVID 1]          -> S1F12  (name list: id, name, units)
S1F17                   -> S1F18  (ONLACK=0, on-line/remote)
S1F15                   -> S1F16  (OFLACK=0, off-line)
S2F17                   -> S2F18  (16-char timestamp)
S2F33                   -> S2F34  (report defined, ACKC6=0)
S2F35                   -> S2F36  (report linked to CEID 2001, ACKC6=0)
S2F37                   -> S2F38  (reporting enabled, ACKC6=0)
S2F41 TRIGGER CEID=2001 -> S6F11 + S2F42 (HCACK=0, event carries report 1)
S2F41 ALARM ALID=1003   -> S5F1 + S2F42 (ALCD bit7 set, text)
S5F5                    -> S5F6   (alarm 1003 in state)
S5F3 (disable)          -> S5F4   (ACKC5=0)
S2F13 [ECID 1001]       -> S2F14  (ECID 1001 = 1000)
S2F15 [ECID 1001 = 500] -> S2F16  (EAC=0)
S2F13 again             -> S2F14  (reads back 500, the write stuck)
S1F99                   -> S9F5   (unknown function)
S7F1                    -> S9F3   (unknown stream)
malformed body          -> S9F7   (illegal data)
```

## Test

With the CMake build:

```bat
ctest --test-dir build --output-on-failure
```

Or run the binary directly (`build\secs-tests.exe` for CMake, `obj\secs-tests.exe` for `compile.bat`).
Exits with status 0 when all checks pass (currently 97 test cases / 357 checks).

## GEM state models

| Model | States |
|-------|--------|
| Communication | Disabled <-> Enabled (Not Communicating <-> Communicating) |
| Control | Off-line <-> On-line (Local <-> Remote) |

`S1F13` moves the tool to Enabled/Communicating when communications are
enabled; it is refused (COMMACK=1) while disabled. `S1F17` brings the tool
On-line in Remote (Local is an operator action on real tools); `S1F15` returns
it to Off-line.

Deliberate simplification: messages other than S1F1/S1F13 are still answered
while the tool is not in Communicating. Strict E30 lets an equipment ignore
them; answering makes lab debugging far easier.

## Variables

| SVID | Name | Kind | Type |
|------|------|------|------|
| 1 | WaferCount | SV | U4 |
| 2 | LastResult | SV | A |
| 3 | RecipeName | SV | A |
| 4 | InspectionCount | SV | U4 |
| 1001 | MaxDefectCount | EC (RW) | U4 |

These are placeholders until real equipment signals are wired in M4.

## Timers

| Timer | Value | Scope |
|-------|-------|-------|
| T3 | 45 s | reply timeout for primaries we sent |
| T7 | 10 s | a connection that never selects, or deselects, is dropped |

T5/T6/T8 are not enforced yet: they only matter for the active (connecting)
side, and this service listens passively. The `TimerService` they need is
already in place.

## Raising events (M4)

Three pieces, each testable on its own:

| Piece | Where | Role |
|-------|-------|------|
| `core::Sender` | `core/sender.h` | the only way gem reaches the wire; `Server` implements it |
| `gem::ReportModel` | `gem/report.h` | S2F33 report contents, S2F35 CEID links, S2F37 enable state |
| `Equipment::post_event` | `gem/equipment.cpp` | builds S6F11 from the model and hands it to the sender |

The host configures reporting first, then the equipment can raise events:

```
S2F33  report 1 = { SVID 1, SVID 2 }        -> S2F34 ACKC6=0
S2F35  CEID 2001 -> { report 1 }             -> S2F36 ACKC6=0
S2F37  enable all events                     -> S2F38 ACKC6=0

equipment.post_event(2001);
// -> S6F11 <L[3] <U4 0> <U4 2001> <L[1] <L[2] <U4 1> <L[2] <U4 0> <A "NONE">>>>>
```

Notes on the behaviour:

- Reporting starts **disabled**, as E30 requires; `post_event()` returns false
  until S2F37 enables the CEID.
- `ReportModel::enabled()` keeps separate enabled/disabled sets so a specific
  enable survives `enable_all(false)` and vice versa.
- An unknown VID contributes an empty string rather than dropping the entry --
  the same tolerance `S1F3` applies to a bad SVID.
- The explicit `post_event(ceid, reports)` overload bypasses the model and the
  enable state; it exists for one-off events and tests.
- `Server::send()` maps onto `send_primary()` with no reply callback, so events
  are fire-and-forget, but T3 still runs and a silent host surfaces as S9F9.

### Remote commands (S2F41)

`s2f41` is a thin dispatch over a registration table:

```cpp
equipment.register_command("TRIGGER", [](const CommandParams& params) {
    // return true -> HCACK 0 (accepted), false -> HCACK 2 (cannot do now)
});
```

HCACK values used: `0` accepted, `1` command not registered, `2` handler refused,
`3` malformed request or a non-ASCII name/value. The reply is
`S2F42 <L[2] <B HCACK> <L[n] <L[2] <A CPNAME> <B CPACK>>>>>`; the parameter
complaint list is empty because a handler accepts or rejects the command as a
whole.

`gem-service` registers one command out of the box, `TRIGGER CEID=<n>`, which
raises that event. It exists so S6F11 can be exercised end to end (and so a
commissioning engineer can make the tool talk) before real machine signals are
wired. START / STOP are deliberately **not** registered: acknowledging them while
nothing actually stops would be a lie the host could act on.

Because the handler raises the event while the command is still being dispatched,
`S6F11` can reach the wire *before* `S2F42`. Both orders are legal; a host must
pair them by transaction rather than by arrival order.

Still missing: nothing calls `post_event()` from a machine signal yet. The trigger side --
host commands (S2F41) or machine signals -- is the next step, and it is also what
finally exercises `send_primary()` and S9F9 on a real socket.

## Alarms (M4)

`gem::AlarmModel` holds the catalogue, the enable state and which alarms are
currently in state. `Equipment::post_alarm(alid, on)` reports one transition:

```
S2F41 ALARM ALID=1003  ->  S5F1 <L[3] <B ALCD> <U4 1003> <A "Camera offline">>>
                           ALCD = 0x84  (bit7 = set, low bits = category 4)
```

Points worth knowing:

- **ALCD bit 7 is the set/clear flag.** Clearing an alarm sends the same ALID with
  bit 7 zero rather than a distinct message. The category in the low 7 bits stays
  the same on both transitions.
- **State is tracked independently of the enable flag.** `S5F3` turning reporting
  off suppresses `S5F1` but the alarm still becomes active, so a later `S5F5`
  reports it. If state depended on the enable flag, disabling reports would
  silently lose alarms.
- **Alarms start enabled**, unlike event reporting: E30 does not require the host
  to switch alarms on before the equipment may raise them.
- `S5F5` answers with the alarms *currently in state*, honouring the requested
  ALID list when the host sends one and its order when it does.
- Three placeholder alarms are seeded (1001/1002/1003) with the same status as the
  placeholder variables: real ids and texts come with the machine signals.

`S5F2` (the host's acknowledgement of `S5F1`) is a secondary and is consumed by the
transaction table, so it needs no handler.

## Equipment constants (M4)

`S2F13` reads, `S2F15` writes:

```
S2F13 <L[n] <U4 ECID>>          -> S2F14 <L[n] <V>>
S2F15 <L[n] <L[2] <U4 ECID> <V>>> -> S2F16 <B EAC>
```

- **An empty S2F13 list returns every constant**, matching how `S1F3` treats an
  empty SVID list.
- **An unknown ECID contributes an empty value** rather than being dropped, so
  the reply stays positionally aligned with the request.
- **S2F15 is all-or-nothing.** Every entry is validated first; if any is unknown
  (`EAC=2`) or read-only (`EAC=3`), nothing is applied. A partial write would
  leave the equipment in a state the host neither asked for nor can observe.
- EAC codes used: `0` accepted, `1` malformed, `2` unknown ECID, `3` read-only.
- A format change is accepted but logged: the host will then get a different
  format back from `S1F3` for that id, which is worth seeing in the log rather
  than discovering later.

Only `ECID 1001` (`MaxDefectCount`) is writable in the seeded data; the SV/DV
entries answer `EAC=3` if a host tries to write them.

## Not yet implemented

Deliberately out of scope so far — tracked for later milestones:

- Machine-signal event triggers -- `post_event()` is reachable through the
  S2F41 `TRIGGER` command, but the real CEID sources (inspection results, tray
  changes) still have to be wired once integration with the machine's signals is decided
- S7 recipe management
- S9F11 data too long — inbound bodies get no length-specific error; an oversized body
  fails decode and comes back as S9F7. The encoder guards the 3-byte length field
  (`codec/encoder.cpp:6`) but throws rather than replying with S9F11

S9F1 (unrecognized device id) is implemented: an inbound data message whose
Session ID is neither 0xFFFF nor the configured id is answered with S9F1 and
dropped, instead of being handled silently.

S9F9 (transaction timer timeout) is implemented — `Server::on_t3` sends it with Session
ID `0xFFFF` and echoes the offending 10-byte header — but nothing calls `send_primary`
yet, so that path has not run end to end.


---

## Message flow

Assembly happens in `main.cpp`; everything below is driven from the server loop.

```
main.cpp
  +-- Dispatcher dispatcher;                 core/dispatcher.cpp
  +-- gem::Equipment equipment(dispatcher);  ctor seeds variables + registers handlers
  +-- hsms::Server server(port, dispatcher);
      +-- server.run();                      select()-driven loop, T3/T7 advanced there
```

Inbound data path:

```
TCP bytes
  -> Server::read_client()        append to rx_
  -> Server::consume_frames()     split by frame length          transport/frame.cpp
  -> Server::on_frame()
       |-- control frame (SType != 0)  -> Select / Deselect / Linktest / T7
       +-- data frame                  -> Server::on_data()
  -> Server::on_data()
       |-- wbit == 0 and a transaction is pending -> on_secondary() -> T3 table
       +-- otherwise                              -> Dispatcher::dispatch()
  -> Dispatcher::dispatch()                                     core/dispatcher.cpp
       |-- handler found -> Reply { secondary = primary + 1, body }
       +-- not found     -> S9F5 (stream known) / S9F3 (stream unknown)
  -> Server::respond() -> Encoder -> send_raw()
```

Outbound (device to host):

```
Server::send_primary(stream, function, body, on_reply, on_timeout)
  -> allocates system_bytes, registers in TransactionTable, arms T3
  -> host secondary arrives -> on_secondary() -> on_reply
  -> T3 expires             -> on_timeout
```

There is no caller of `send_primary` yet: S5F1 and S6F11 reporting are not
wired in, so the service is currently request/response only.

## Supported primaries

Registered in `Equipment::register_handlers` (`gem/equipment.cpp`):

| Primary | Secondary | Handler | Line |
|---------|-----------|---------|------|
| S1F1  | S1F2  | `on_are_you_there`            | 378 |
| S1F3  | S1F4  | `on_selected_status`          | 433 |
| S1F11 | S1F12 | `on_status_namelist`          | 455 |
| S1F13 | S1F14 | `on_establish_communications` | 384 |
| S1F15 | S1F16 | `on_request_offline`          | 405 |
| S1F17 | S1F18 | `on_request_online`           | 418 |
| S2F13 | S2F14 | `on_equipment_constant`       | 607 |
| S2F15 | S2F16 | `on_new_equipment_constant`   | 628 |
| S2F17 | S2F18 | `on_date_time`                | 478 |
| S2F33 | S2F34 | `on_define_report`            | 158 |
| S2F35 | S2F36 | `on_link_event_report`        | 189 |
| S2F37 | S2F38 | `on_enable_event`             | 219 |
| S2F41 | S2F42 | `on_host_command`             | 503 |
| S5F3  | S5F4  | `on_disable_alarm`            | 567 |
| S5F5  | S5F6  | `on_list_alarms`              | 586 |

Sent by the equipment (no primary to dispatch):

| Message | Entry point | Line |
|---------|-------------|------|
| S5F1  | `post_alarm` | 545 |
| S6F11 | `send_s6f11` | 66  |

Anything else reaches `Dispatcher::dispatch()` and comes back as an S9 error
(`core/dispatcher.cpp:44`), so an unimplemented primary never leaves the host
waiting on T3.

Two behaviours in `dispatch()` worth knowing:

- the secondary function is always `primary + 1`, clamped at 255;
- a handler cannot turn a no-reply request into a reply — `wbit == 0` forces
  `reply.send = false` regardless of what the handler set.

---

## License

MIT — see [LICENSE](LICENSE).

Author: 曹远利 ([@fx3939](https://github.com/fx3939))
