# Review priorities

**R39 is installed.** The next stationary run will check the manual start, intake temperature and voltage across the former idle boundary, warning behaviour and return to listen-only. The ECU switches off with ignition while the display retains power. Missing replies cannot establish zero RPM.

A subsequent development build passed offline tests for trip storage and USB handling. With no receiver data, a full 120-sample trip uses 2,408 bytes instead of 4,808. The dashboard verifies saved data before restarting and allows a manual retry after a storage failure. The Windows tools check that the USB connection is stable before opening the port. These changes await hardware verification and are separate from installed R39.

| Area | Remaining evidence |
|---|---|
| Live integration | Verify acquisition, timing and physical display recovery under concurrent RaceBox reception on the connected build. |
| Recording | Verify a fresh combined save after an orderly session and compare its parked download with the recorded data. |
| GPS | Use the optional RaceBox Mini S for GPS and the engine view without a fix. The wired receiver is shelved. Validate speed and reconnection separately. |
| Accessories | Indoor DLight and simulated stick checks passed. Keep CAN on Port B and reserve Port C for the separately powered stick. Running RPM freshness needs separate evidence. |
| More channels | Require verified scaling and attribution before presenting further values as live. Preserve the 20 Hz engine schedule and allow at most one outstanding transaction. |

Reviewers can help by tracing when retries remain unambiguous, when the display clears expired values and how the controller retires before Wi-Fi starts.

## R30 indoor results

The dashboard now has a CAN-off test page for DLight automatic brightness and a simulated 15-pixel shift ramp for the Grove RGB LED Stick (WS2813 Mini). The preview runs on screen without the stick connected. Physical output requires a deliberate hold, separate protected power, compatible signal levels and no wired GPS on Port C. Port B stays dedicated to CAN.

The signed candidate passed offline checks for sensor loss and recovery, dimming, timing, release blanking and simulated output faults. The signed wireless installation and passive startup passed. With CAN off, DLight responded from darkness to over 1,000 lux. The backlight setting rose from 20% to 100% and returned to 20%. All 15 LEDs lit in green, amber and red order and went dark on release. The stick used a separately powered U151 on Port C with the wired GPS disconnected. Live RPM cues remain disabled. The source snapshot here covers R29.

## R31 indoor results

R31 adds automatic brightness and paired RPM to the driving display. DLight readings fit between completed requests. Missing sensor data selects 60% brightness and warnings restore full brightness. The parked simulator exercises the driving display and 15-pixel stick together with CAN off. Live shift lights remain disabled until independent RPM freshness and visible response measurements pass.

Offline sensor, display, logger and signed transfer checks passed. Wireless installation and passive startup passed. With CAN off, the backlight setting rose from 20% to 100% and returned to 20%. The operator confirmed the dashboard bar tracked the physical stick and the LEDs went dark on release. These were simulated engine readings. R18 remains the 15-minute vehicle benchmark.

## Accessory power

The installation target is one regulated source with two protected 5 V outputs. USB-A feeds the ToughC5 with DLight on A and isolated CAN on B. USB-C feeds the U151 and stick. Port C provides data and ground through the [U151 input](https://docs.m5stack.com/en/unit/typec2grove), which leaves the supply pin disconnected. Keep the wired GPS disconnected.

We ruled out direct stick power from Port C for this build. The Tough rail readings exceeded the LED sheet’s 5.3 V absolute maximum, and the available combined port current is unconfirmed. Voltage at the LED pins was not measured. No direct-power trial or vehicle supply qualification has been performed.

## R32 instrument candidate

Coolant alternates with COLD or WARMING below 80 °C. Amber numerals start at 105 °C. Above or at 110 °C for more than five continuous seconds a pulsing red HOT alert takes over the driving screen. It clears below 107 °C on fresh evidence. Low and high ECU supply warnings use sustained measurements and ignore startup. These are project settings. They do not establish engine operating limits.

The R32 three-minute stationary session kept the first two minutes for RPM timing. Eligible later slots substituted an intake and ECU supply read at most once per second. R37 subsequently moved these reads between engine requests. Physical shift lights remain disabled. Fan reporting awaits a verified source.

An ideal offline schedule exercised 3,580 exchanges including 55 substitutions. Typed reply checks, gauge timing, missing data and recovery, logger tests and signed loopback passed. The R32 signed wireless installation was accepted. Eight passive USB checks and the on-screen listen-only indication passed. See the [R32 stationary result](RESULTS.md#r32-stationary-dashboard-check).

## Offline development after R32

The browser rehearsal starts in a passive state and requires fresh local confirmation. Reset, power loss and loss of supervision invalidate the current rehearsal. The adaptive layout removes stale speed immediately, switches to the engine view after three seconds and waits for 1.5 seconds of stable fixes before returning to the road view. The colour bar is illustrative. R32 required a laptop for commissioning. R38 subsequently demonstrated standalone operation. The host installer recognises R32 in maintenance mode and checks a proposed signed release against the current version before USB pairing.
