# Caterham MBE dashboard

**R48 installed · 30 December 2026** · [Installation evidence](RESULTS.md#r48-installation) · [Architecture review](RESULTS.md#r48-architecture-review) · [Remaining work](ROADMAP.md)

The dashboard went straight from R46 to R48 over paired Wi-Fi. After local acceptance, the device confirmed the running image and a quiet startup. A later USB session reached the passive service screen. The code review is complete. The next milestone is fitting the display and controls.

The dashboard starts in listen-only mode. The operator can enable AUTO locally for each image. In AUTO the firmware watches for recognised ECU traffic before starting an authorised read-only session. The physical controls and operation in motion still need confirmation.

| Milestone | Evidence |
| --- | --- |
| R50 | Signed candidate. A parked preview exercises a 15-pixel shift light through a PbHub. Driving output defaults off pending hardware checks. |
| R49 | Earlier signed candidate. A parked dashboard can accept the next update with one local hold after wake. Discovery, confirmation, rollback decisions and readback passed offline checks. |
| R48 | Installed and retained. A separate three-hour simulation sustained 20 engine replies per second. Save retry, standby and display checks passed offline. |
| R47 | Comparison build only. Offline checks covered automatic wake, touch lock, two-button gestures and parked service access. |
| R46 | Previous installed release. Earlier standby and revised key-on and shutdown displays passed offline checks. Parked current remains unmeasured on this release. |
| R45 | The display woke when the ignition was switched on. |
| R43 | Two stationary starts shared one saved trip. The reader resumed after a brief interruption. |
| R42 | A standalone run recorded 3,035 fresh engine replies at 20 Hz. The longest gap was 50.876 ms. |
| R40–R41 | The dashboard saved trips for Wi-Fi download. R41 recorded intake temperature, supply voltage and arbitration counts. |
| R37–R39 | A three-minute run reached 20 Hz, followed by manual standalone operation and wider use of auxiliary reads. |

[Measured results and simulations](RESULTS.md) · [Remaining checks](ROADMAP.md)

The ToughC5 uses an isolated CAN interface for read-only diagnostics and receives GPS data from a RaceBox Mini S over Bluetooth. Parked Wi-Fi handles log downloads and signed updates.

**Public source snapshot** The [R29 engineering review archive](Caterham-MBE-R29-Review.zip) dates from 24 December 2026. The Windows examples belong to that snapshot. Later excerpts and simulations are labelled separately. The [GPS display excerpt](R9/workshop/mini_drive.hpp) now shows R48 speed handling. The ZIP is unchanged. The [checksum list](SHA256SUMS.txt) covers the 29 December 2026 public R46 review snapshot, including the ZIP. The three Markdown files and GPS excerpt have changed since then. Firmware packages and installers remain private.

## R50 candidate

The shift light and ambient sensor share the expansion bus. Both buttons keep their existing controls. The parked sweep runs with CAN off and uses simulated RPM. The pattern builds through green, amber and red before the full bar pulses red.

Offline checks covered the light commands, stale readings, sensor fallback, button controls and hub reconnection. Both predecessor installers staged the full signed application in simulated flash. The R50 application is 3,616 bytes larger than R49. Colour order, actual light timing, standby current and behaviour during power loss remain unverified. A separately powered light can retain its last colour after a communication failure.

## R49 candidate

The parked service screen now opens directly into Wi-Fi. The laptop locates an awake dashboard and offers a signed release. One deliberate hold authorises installation. The new image runs its own startup checks and the laptop verifies the retained application. Upgrading from R48 still uses its existing update menu. R48 remains installed.

Removing the separate test screens reduced the compiled project from 6,036 to 5,492 source lines. The application fell from 1,823,328 to 1,809,088 bytes. A host simulation replayed 18,872 recorded exchanges. These results cover software only. The new update flow still needs confirmation on the dashboard.

## Offline driving display

[Open the synthetic demonstration source](Offline/Seven-Demo.html) or download its raw HTML and open it locally. The self-contained demo compares the engine and GPS layouts, simulates a 15-light bar and rehearses a manual start without a laptop. It uses generated values only. [C++ controls](Offline/controls.hpp) and [the replay model](Offline/model.cpp) are included. The browser module has no imports or hardware access.

## R32 instrument preview

The [gauge logic](R32/instruments.hpp) and [screen rendering](R32/gauge_paint.hpp) are selected source excerpts from the signed build. They use the R32 display interface. The earlier R29 snapshot and download remain separate. [Testing and limitations](ROADMAP.md#r32-instrument-candidate).

## Reading the code

These steps describe the R29 review material. The Windows files are historical examples. The R48, R49 and R50 loggers are outside this public snapshot.

1. Start at R9/display/tough_compile.cpp. R9_LIVE and CONNECTED_DASH select the R29 integration. The two reader_*.inc files show the assembled R29 application logic. Older R8r headers supply shared controller and timing code.
2. Follow the transaction in reader_loop.inc, then inspect acquisition.hpp, output.hpp, commission.hpp and live_fields.hpp for display ownership, expiry and fault priority.
3. See idle_wifi.hpp and connected.hpp for the handover. In R9/workshop, mini_client.hpp and mini_stream.hpp handle RaceBox reception. radio_policy.hpp, transfer.hpp and upgrade.hpp cover parked services.
4. Windows contains the matching extended logger as text. Start with control.ps1.txt and parser.ps1.txt. The serial port is a placeholder. Selected tests and composition scripts illustrate the checks used during development.

## Scope
Static source review only. The archive omits deployment tooling, artwork, dependencies, credentials, pairing material, keys, device configuration, firmware images, raw telemetry, Git history and private discussions. It cannot be built or flashed as supplied. Test literals are examples.

The ECU stays locked. The dashboard starts listen-only. Active diagnostics require deliberate authorisation and allowlisted reads with one request outstanding. Expired or unmatched values lose live status. An uncertain transmission must never be silently repeated. Original instruments remain in use.

## Track mode preview

Download [the self-contained track demo](Offline/Track-Demo.html) and open it locally. Pick one of two generated layouts sharing a fictional paddock. Confirm the matching layout to replay simulated recording, laps, distance-based delta and session peaks. The [portable model](Offline/track.cpp) has no device transport. Commands remain in memory. Recording status, GPS fixes and engine channels are simulated. No live timing or app integration is claimed.

A separate indoor laptop check confirmed Mini S start, reconnect with recording enabled, stop and restoration of the original settings. The receiver reported paused while awaiting a GPS fix even though the status query showed enabled. A dashboard should distinguish armed, paused and recording. R34 subsequently demonstrated direct control indoors. Phone import remains unverified.

### Direct recording control experiment

A separate C5 link includes a CAN-off workshop [panel](Offline/record_panel.hpp) and [recording controller](Offline/recorder.hpp). The public snapshot includes the portable [protocol checks](Offline/record_check.cpp) and [mock touchscreen and Bluetooth adapter checks](Offline/panel_check.cpp). These run offline with synthetic inputs. The adapter needs the private build overlay and C5 libraries for integration. No public firmware package is provided. Both host checks passed. See the [R34 indoor result](RESULTS.md#r34-indoor-result) for the later hardware check. GPS capture in motion and phone import remain pending.
