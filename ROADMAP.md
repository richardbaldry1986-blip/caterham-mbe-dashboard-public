# Review priorities

**R50 is installed.** [R51](RESULTS.md#r51-button-mapping) is the signed candidate for the next approved installation. The [bench result](RESULTS.md#r50-installation) confirms the direct move from R48. The [installer review](RESULTS.md#r50-installer-review) and [offline lighting tests](RESULTS.md#r50-shift-lights) cover separate checks.

## Next steps

1. **Complete the physical fit.** Verify mounting, connector engagement, sealing, protected power, cable support and service access. Retain the existing instruments.
2. **Check AUTO before standalone use.** The update can carry an existing selection forward. If needed, enable AUTO on the parked display. Confirm the behaviour at the next planned stationary check. Measure the parked current with the final assembly.
3. **Confirm the controls and display in use.** After installation check blue for preview, red for exit and both buttons together during normal use. A 1.5-second hold toggles touch lock while live. A five-second hold opens service while parked and quiet. Observe ignition wake, cranking, live readings, warning visibility, data loss, shutdown and dark parking. Check GPS handover and reconnection when a fix is available.
4. **Retrieve the next saved trip.** Check the recording version and missing values after a wireless download. Full journey recording remains an offline study. The next development step is to show that delayed storage cannot disrupt display updates.

## Shift light qualification

The R50 parked sweep can exercise the light path without an engine request. Check actual colour order, brightness, protected power and signal compatibility. Confirm the LEDs clear on reset, stale data and loss of control even if the stick remains powered. If a stale indication persists, resolve the power or control issue before enabling driving cues.

The target is at least 20 fresh readings per second against an independent reference with changing RPM. The 95th percentile interval must be at most 60 ms and the healthy maximum at most 100 ms. Measure end-to-end visible response separately, with a 95th percentile of at most 100 ms and a maximum of 150 ms. Software simulations and earlier indoor demonstrations cannot establish these results.

## Parked operation

The intended AUTO sequence starts with a dark display. Recognised ECU activity brings up the artwork during passive checks. Fresh readings then take over. Silence clears the readings. After a clean stop the dashboard saves and checks the trip. A disconnected lead can also cause silence. Faults and active warnings keep priority. Actual parked current on the final assembly remains unknown.

Reviewers can trace when retries remain unambiguous, when the display clears expired values and how the controller retires before Wi-Fi starts.

## R30 indoor results

R30 introduced a CAN-off test page for DLight automatic brightness and a simulated 15-pixel shift ramp for the Grove RGB LED Stick (WS2813 Mini). The preview runs on screen without the stick connected. On that build physical output required a deliberate hold, separate protected power, compatible signal levels and no wired GPS on Port C. Port B stays dedicated to CAN.

The signed candidate passed offline checks for sensor loss and recovery, dimming, timing, release blanking and simulated output faults. The signed wireless installation and passive startup passed. With CAN off, DLight responded from darkness to over 1,000 lux. The backlight setting rose from 20% to 100% and returned to 20%. All 15 LEDs lit in green, amber and red order and went dark on release. The stick used a separately powered U151 on Port C with the wired GPS disconnected. Live RPM cues remain disabled. The source snapshot here covers R29.

## R31 indoor results

R31 adds automatic brightness and paired RPM to the driving display. DLight readings fit between completed requests. Missing sensor data selects 60% brightness and warnings restore full brightness. The parked simulator exercises the driving display and 15-pixel stick together with CAN off. Live shift lights remain disabled until independent RPM freshness and visible response measurements pass.

Offline sensor, display, logger and signed transfer checks passed. Wireless installation and passive startup passed. With CAN off, the backlight setting rose from 20% to 100% and returned to 20%. The operator confirmed the dashboard bar tracked the physical stick and the LEDs went dark on release. These were simulated engine readings. R18 remains the 15-minute vehicle benchmark.

## Accessory power

R48 through R51 reserve Port C for the dual buttons. R50 and R51 use the PbHub on Port A alongside the ambient sensor. The stick retains a separate regulated supply. Port B stays dedicated to isolated CAN. The earlier direct-port demonstrations above used a different signal route.

We ruled out direct stick power from Port C for this build. The Tough rail readings exceeded the LED sheet’s 5.3 V absolute maximum, and the available combined port current is unconfirmed. Voltage at the LED pins was not measured. No direct-power trial or vehicle supply qualification has been performed.

## R32 instrument candidate

Coolant alternates with COLD or WARMING below 80 °C. Amber numerals start at 105 °C. Above or at 110 °C for more than five continuous seconds a pulsing red HOT alert takes over the driving screen. It clears below 107 °C on fresh evidence. Low and high ECU supply warnings use sustained measurements and ignore startup. These are project settings. They do not establish engine operating limits.

The R32 three-minute stationary session kept the first two minutes for RPM timing. Eligible later slots substituted an intake and ECU supply read at most once per second. R37 subsequently moved these reads between engine requests. Physical shift lights remain disabled. Fan reporting awaits a verified source.

An ideal offline schedule exercised 3,580 exchanges including 55 substitutions. Typed reply checks, gauge timing, missing data and recovery, logger tests and signed loopback passed. The R32 signed wireless installation was accepted. Eight passive USB checks and the on-screen listen-only indication passed. See the [R32 stationary result](RESULTS.md#r32-stationary-dashboard-check).

## Offline development after R32

The browser rehearsal starts in a passive state and requires fresh local confirmation. Reset, power loss and loss of supervision invalidate the current rehearsal. The adaptive layout removes stale speed immediately, switches to the engine view after three seconds and waits for 1.5 seconds of stable fixes before returning to the road view. The colour bar is illustrative. R32 required a laptop for commissioning. R38 subsequently demonstrated standalone operation. The host installer recognises R32 in maintenance mode and checks a proposed signed release against the current version before USB pairing.
