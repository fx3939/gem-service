# gem-service

C++20 implementation of the HSMS / SECS-II / GEM stack for semiconductor equipment.
No third-party dependencies: MSVC + CMake + Ninja.

Covers milestones M0–M4:

| Area | What is implemented |
|---|---|
| HSMS (SEMI E37) | frame + header codec, single-session TCP server, Select / Deselect / Linktest / Separate, T3 / T7 timers |
| SECS-II (SEMI E5) | all 14 format codes, nested lists, 1/2/3-byte length fields, bounds checking |
| Dispatcher | S9 error replies (S9F1/F3/F5/F7/F9), transaction table, `select()`-driven event loop |
| GEM (SEMI E30) | communication / control state models, SV/DV/EC variable table |
| Reporting | S2F33 / S2F35 / S2F37 report model, S6F11 events, S5F1 / S5F3 / S5F5 alarms |
| Misc | S2F13 / S2F15 equipment constants, S2F41 / S2F42 host commands |

## Build

Requirements: Visual Studio (Desktop development with C++), CMake and Ninja.

From an "x64 Native Tools Command Prompt for VS":

```bat
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
```

`build.bat` does the same from the command line. From a normal terminal, set
`VCVARS` to your `vcvars64.bat` first (see the top of `build.bat`).
`compile.bat` is a plain `cl.exe` fallback (no CMake); `run.bat` builds with it,
starts the service, runs `host_sim` and prints both logs.

## Run

```bat
build\gem-service.exe 5000          :: port 5000, device id 1 (default)
build\gem-service.exe 5000 7        :: port 5000, device id 7
```

Listens on the given port (default 5000). The optional second argument is the
HSMS device id (Session ID), range 1..65534; it must match the host
configuration. Data messages with another Session ID are dropped and answered
with S9F1.

`host_sim` is a small host simulator that walks the whole message surface:

```bat
build\host_sim.exe 5000
```

`run.bat [port]` builds and runs both sides in one go (logs in
`obj\run-server.log` and `obj\run-host.log`).

## Test

```bat
ctest --test-dir build --output-on-failure
```

or just `build\secs-tests.exe`. 97 test cases / 357 checks.

![secs-tests output](docs/tests.png)

## Layout

```
src/
  transport/   HSMS framing and session server
  codec/       SECS-II item model, encoder, decoder
  core/        timer service, dispatcher, transaction table, Sender interface
  gem/         E30 state models, variable table, report/alarm models, handlers
  util/        command-line helpers
  main.cpp     gem-service host
tools/host_sim.cpp   host simulator
tests/               test harness + unit tests
```

## Messages

Handled primaries (see `Equipment::register_handlers`):

| Primary | Secondary | Primary | Secondary |
|---|---|---|---|
| S1F1 | S1F2 | S2F13 | S2F14 |
| S1F3 | S1F4 | S2F15 | S2F16 |
| S1F11 | S1F12 | S2F17 | S2F18 |
| S1F13 | S1F14 | S2F33 | S2F34 |
| S1F15 | S1F16 | S2F35 | S2F36 |
| S1F17 | S1F18 | S2F37 | S2F38 |
| S5F3 | S5F4 | S2F41 | S2F42 |
| S5F5 | S5F6 | | |

Sent by the equipment: S5F1 (alarm), S6F11 (event). Unhandled primaries get
S9F3 (unknown stream) or S9F5 (unknown function); malformed bodies get S9F7.

## Timers and state models

| Timer | Value | Scope |
|---|---|---|
| T3 | 45 s | reply timeout for primaries sent by the equipment |
| T7 | 10 s | connection that never selects / deselects is dropped |

T5 / T6 / T8 are not enforced (passive side).

Communication state: Disabled ↔ Enabled (Not Communicating ↔ Communicating).
Control state: Off-line ↔ On-line (Local ↔ Remote). `S1F13` establishes
communications, `S1F17` goes On-line Remote, `S1F15` goes Off-line.

Seeded variables: SVID 1 WaferCount, 2 LastResult, 3 RecipeName, 4
InspectionCount; ECID 1001 MaxDefectCount (R/W).

## Not implemented

- machine-signal event sources (for now events can be raised with S2F41 `TRIGGER`)
- S7 recipe management
- S9F11 for oversized bodies (they come back as S9F7)

## License

MIT — see [LICENSE](LICENSE).

Author: 曹远利 ([@fx3939](https://github.com/fx3939))
