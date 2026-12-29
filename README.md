# Caterham MBE dashboard
**R48 signed candidate · R46 installed** [R48](RESULTS.md#r48-architecture-review) builds on the [R47 driver controls](RESULTS.md#r47-driver-controls). The upgrade from R46 was verified offline. Neither candidate has run on the car.

**R46 installation · 29 December 2026** The signed Wi-Fi update passed the retained-image and quiet startup checks. The dashboard starts in listen-only mode. Once the owner enables AUTO for the installed image, the dashboard can start a standalone session when it recognises ECU traffic.

| Milestone | Evidence |
| --- | --- |
| R48 | A three-hour simulation sustained 20 engine replies per second. Standby, save retry and display regressions passed. |
| R47 | Offline checks covered automatic wake, touch lock, two-button gestures and parked service access. |
| R46 | Earlier standby and revised key-on and shutdown displays passed offline checks. Parked current remains unmeasured on this release. |
| R45 | The display woke when the ignition was switched on. |
| R43 | Two stationary starts shared one saved trip. The reader resumed after a brief interruption. |
| R42 | A standalone run recorded 3,035 fresh engine replies at 20 Hz. The longest gap was 50.876 ms. |
| R40–R41 | The dashboard saved trips for Wi-Fi download. R41 recorded intake temperature, supply voltage and arbitration counts. |
| R37–R39 | A three-minute run reached 20 Hz, followed by manual standalone operation and wider use of auxiliary reads. |

[Measured results and simulations](RESULTS.md) · [Remaining checks](ROADMAP.md)

The ToughC5 uses an isolated CAN interface for read-only diagnostics and receives GPS data from a RaceBox Mini S over Bluetooth. Parked Wi-Fi handles log downloads and signed updates.

**Public source snapshot** The [R29 engineering review archive](Caterham-MBE-R29-Review.zip) dates from 24 December 2026. The Windows examples belong to that snapshot. Later excerpts and simulations are labelled separately. The [GPS display excerpt](R9/workshop/mini_drive.hpp) now shows R48 speed handling. The ZIP and checksums still describe the original R29 snapshot. Firmware packages and installers remain private.

## Offline driving display

[Open the synthetic demonstration source](Offline/Seven-Demo.html) or download its raw HTML and open it locally. The self-contained demo compares the engine and GPS layouts, simulates a 15-light bar and rehearses a manual start without a laptop. It uses generated values only. [C++ controls](Offline/controls.hpp) and [the replay model](Offline/model.cpp) are included. The browser module has no imports or hardware access.

## R32 instrument preview

The [gauge logic](R32/instruments.hpp) and [screen rendering](R32/gauge_paint.hpp) are selected source excerpts from the signed build. They use the R32 display interface. The earlier R29 snapshot and download remain separate. [Testing and limitations](ROADMAP.md#r32-instrument-candidate).

## Reading the code
1. Start at R9/display/tough_compile.cpp. R9_LIVE and CONNECTED_DASH select the R29 integration. The two reader_*.inc files show the assembled R29 application logic. Older R8r headers supply shared controller and timing code.
2. Follow the transaction in reader_loop.inc, then inspect acquisition.hpp, output.hpp, commission.hpp and live_fields.hpp for display ownership, expiry and fault priority.
3. See idle_wifi.hpp and connected.hpp for the handover. In R9/workshop, mini_client.hpp and mini_stream.hpp handle RaceBox reception. radio_policy.hpp, transfer.hpp and upgrade.hpp cover parked services.
4. Windows contains the matching extended logger as text. Start with control.ps1.txt and parser.ps1.txt. The serial port is a placeholder. Selected tests and composition scripts illustrate the checks used during development.

## Scope
Static source review only. The archive omits deployment tooling, artwork, dependencies, credentials, pairing material, keys, device configuration, firmware images, raw telemetry, Git history and private discussions. It cannot be built or flashed as supplied. Test literals are examples. SHA256SUMS.txt covers all other files.

The ECU stays locked. The dashboard starts listen-only. Active diagnostics require deliberate authorisation and allowlisted reads with one request outstanding. Expired or unmatched values lose live status. An uncertain transmission must never be silently repeated. Original instruments remain in use.

## Track mode preview

Download [the self-contained track demo](Offline/Track-Demo.html) and open it locally. Pick one of two generated layouts sharing a fictional paddock. Confirm the matching layout to replay simulated recording, laps, distance-based delta and session peaks. The [portable model](Offline/track.cpp) has no device transport. Commands remain in memory. Recording status, GPS fixes and engine channels are simulated. No live timing or app integration is claimed.

A separate indoor laptop check confirmed Mini S start, reconnect with recording enabled, stop and restoration of the original settings. The receiver reported paused while awaiting a GPS fix even though the status query showed enabled. A dashboard should distinguish armed, paused and recording. R34 subsequently demonstrated direct control indoors. Phone import remains unverified.

### Direct recording control experiment

A separate C5 link includes a CAN-off workshop [panel](Offline/record_panel.hpp) and [recording controller](Offline/recorder.hpp). The public snapshot includes the portable [protocol checks](Offline/record_check.cpp) and [mock touchscreen and Bluetooth adapter checks](Offline/panel_check.cpp). These run offline with synthetic inputs. The adapter needs the private build overlay and C5 libraries for integration. No public firmware package is provided. Both host checks passed. See the [R34 indoor result](RESULTS.md#r34-indoor-result) for the later hardware check. GPS capture in motion and phone import remain pending.
