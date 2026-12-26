# Caterham MBE dashboard
R29 engineering review • 24 December 2026

The ToughC5 shows coolant temperature, throttle voltage and live polling rate. The design connects an isolated CAN interface to a locked MBE ECU and integrates a RaceBox Mini S over Bluetooth. Parked Wi-Fi handles log downloads and signed updates.

**Evidence boundary**  R18 completed the stationary vehicle trial. R32 is installed and passive. Vehicle testing is pending. See RESULTS.md for the measured outcomes and ROADMAP.md for open work.

## Offline driving display

[Open the synthetic demonstration source](Offline/Seven-Demo.html) or download its raw HTML and open it locally. The self-contained demo compares the engine and GPS layouts, simulates a 15-light bar and rehearses a manual start without a laptop. It uses generated values only. [C++ controls](Offline/controls.hpp) and [the replay model](Offline/model.cpp) are included. The browser module has no imports or hardware access.

## R32 instrument preview

The [gauge logic](R32/instruments.hpp) and [screen rendering](R32/gauge_paint.hpp) are selected source excerpts from the signed build. They use the R32 display interface. The earlier R29 snapshot and download remain separate. [Testing and limitations](ROADMAP.md#r32-instrument-candidate).

## Reading the code
1. Start at R9/display/tough_compile.cpp. R9_LIVE and CONNECTED_DASH select the current integration. The two reader_*.inc files show the assembled R29 application logic. Older R8r headers supply shared controller and timing code.
2. Follow the transaction in reader_loop.inc, then inspect acquisition.hpp, output.hpp, commission.hpp and live_fields.hpp for display ownership, expiry and fault priority.
3. See idle_wifi.hpp and connected.hpp for the handover. In R9/workshop, mini_client.hpp and mini_stream.hpp handle RaceBox reception. radio_policy.hpp, transfer.hpp and upgrade.hpp cover parked services.
4. Windows contains the matching extended logger as text. Start with control.ps1.txt and parser.ps1.txt. The serial port is a placeholder. Selected tests and composition scripts illustrate the checks used during development.

## Scope
Static source review only. The archive omits deployment tooling, artwork, dependencies, credentials, pairing material, keys, device configuration, firmware images, raw telemetry, Git history and private discussions. It cannot be built or flashed as supplied. Test literals are examples. SHA256SUMS.txt covers all other files.

The ECU stays locked. The dashboard starts listen-only. Active diagnostics require deliberate authorisation and allowlisted reads with one request outstanding. Expired or unmatched values lose live status. An uncertain transmission must never be silently repeated. Original instruments remain in use.
## Track mode preview

Download [the self-contained track demo](Offline/Track-Demo.html) and open it locally. Pick one of two generated layouts sharing a fictional paddock. Confirm the matching layout to replay simulated recording, laps, distance-based delta and session peaks. The [portable model](Offline/track.cpp) has no device transport. Commands remain in memory. Recording status, GPS fixes and engine channels are simulated. No live timing or app integration is claimed.

A separate indoor laptop check confirmed Mini S start, reconnect with recording enabled, stop and restoration of the original settings. The receiver reported paused while awaiting a GPS fix even though the status query showed enabled. A dashboard should distinguish armed, paused and recording. Direct Tough control and phone import remain unverified.

### Direct recording control experiment

A separate C5 link includes a CAN-off workshop [panel](Offline/record_panel.hpp) and [recording controller](Offline/recorder.hpp). The public snapshot includes the portable [protocol checks](Offline/record_check.cpp) and [mock touchscreen and Bluetooth adapter checks](Offline/panel_check.cpp). These run offline with synthetic inputs. The adapter needs the private build overlay and C5 libraries for integration. No public firmware package is provided. Both host checks passed. Actual Tough recording control, GPS capture and phone import remain pending.
