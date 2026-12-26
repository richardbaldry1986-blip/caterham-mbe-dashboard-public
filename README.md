# Caterham MBE dashboard
R29 engineering review • 24 December 2026

The ToughC5 shows coolant temperature, throttle voltage and live polling rate. The design connects an isolated CAN interface to a locked MBE ECU and integrates a RaceBox Mini S over Bluetooth. Parked Wi-Fi handles log downloads and signed updates.

**Evidence boundary**  R18 completed the stationary vehicle trial. R31 is installed. R32 is an offline candidate. See RESULTS.md for the measured outcomes and ROADMAP.md for open work.

## R32 instrument preview

The [gauge logic](R32/instruments.hpp) and [screen rendering](R32/gauge_paint.hpp) are selected source excerpts from the signed offline candidate. They use the R32 display interface. The earlier R29 snapshot and download remain separate. [Testing and limitations](ROADMAP.md#r32-instrument-candidate).

## Reading the code
1. Start at R9/display/tough_compile.cpp. R9_LIVE and CONNECTED_DASH select the current integration. The two reader_*.inc files show the assembled R29 application logic. Older R8r headers supply shared controller and timing code.
2. Follow the transaction in reader_loop.inc, then inspect acquisition.hpp, output.hpp, commission.hpp and live_fields.hpp for display ownership, expiry and fault priority.
3. See idle_wifi.hpp and connected.hpp for the handover. In R9/workshop, mini_client.hpp and mini_stream.hpp handle RaceBox reception. radio_policy.hpp, transfer.hpp and upgrade.hpp cover parked services.
4. Windows contains the matching extended logger as text. Start with control.ps1.txt and parser.ps1.txt. The serial port is a placeholder. Selected tests and composition scripts illustrate the checks used during development.

## Scope
Static source review only. The archive omits deployment tooling, artwork, dependencies, credentials, pairing material, keys, device configuration, firmware images, raw telemetry, Git history and private discussions. It cannot be built or flashed as supplied. Test literals are examples. SHA256SUMS.txt covers all other files.

The ECU stays locked. The dashboard starts listen-only. Active diagnostics require deliberate authorisation and allowlisted reads with one request outstanding. Expired or unmatched values lose live status. An uncertain transmission must never be silently repeated. Original instruments remain in use.