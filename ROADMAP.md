# Review priorities

**R48 is installed.** The [retained-image check](RESULTS.md#r48-installation) and [architecture review](RESULTS.md#r48-architecture-review) are complete. The next milestone is a secure, serviceable installation. Existing instruments remain in use.

The intended AUTO sequence starts with a dark parked display. Recognised ECU activity brings up the startup artwork while the dashboard checks the traffic. Fresh readings then take over. If the ECU goes quiet, the dashboard clears readings and waits for a clean stop before saving and checking the trip. A disconnected lead can also cause silence. Faults and active warnings keep priority.

| Area | Remaining work |
| --- | --- |
| Driver controls | Confirm the button unit. Check the 1.5-second dual hold for touch lock while live and the five-second dual hold for service while parked. USB service access was observed on the temporary assembly. |
| Fit and power | Check enclosure clearance, connector engagement, sealing, branch protection, cable support and access for service. |
| Standalone operation | Confirm AUTO for this image. Observe wake, cranking, live values and shutdown in normal use. Parked current remains unknown on R48. |
| Recording | Check trip saving and Wi-Fi retrieval in the final installation. |
| GPS | Confirm RaceBox Mini S speed, freshness and reconnection in motion. The engine view remains available without a fix. |
| Shift lights | Keep physical output disabled until power, timing and blanking on stale data have been checked. |

Reviewers can help by tracing when retries remain unambiguous, when the display clears expired values and how the controller retires before Wi-Fi starts.

## R30 indoor results

R30 introduced a CAN-off test page for DLight automatic brightness and a simulated 15-pixel shift ramp for the Grove RGB LED Stick (WS2813 Mini). The preview runs on screen without the stick connected. On that build physical output required a deliberate hold, separate protected power, compatible signal levels and no wired GPS on Port C. Port B stays dedicated to CAN.

The signed candidate passed offline checks for sensor loss and recovery, dimming, timing, release blanking and simulated output faults. The signed wireless installation and passive startup passed. With CAN off, DLight responded from darkness to over 1,000 lux. The backlight setting rose from 20% to 100% and returned to 20%. All 15 LEDs lit in green, amber and red order and went dark on release. The stick used a separately powered U151 on Port C with the wired GPS disconnected. Live RPM cues remain disabled. The source snapshot here covers R29.

## R31 indoor results

R31 adds automatic brightness and paired RPM to the driving display. DLight readings fit between completed requests. Missing sensor data selects 60% brightness and warnings restore full brightness. The parked simulator exercises the driving display and 15-pixel stick together with CAN off. Live shift lights remain disabled until independent RPM freshness and visible response measurements pass.

Offline sensor, display, logger and signed transfer checks passed. Wireless installation and passive startup passed. With CAN off, the backlight setting rose from 20% to 100% and returned to 20%. The operator confirmed the dashboard bar tracked the physical stick and the LEDs went dark on release. These were simulated engine readings. R18 remains the 15-minute vehicle benchmark.

## Accessory power

R48 reserves Port C exclusively for the dual buttons introduced in the R47 design. Leave the physical light strip and wired GPS disconnected. The shift preview runs on screen. The separate supply and strip references above describe earlier hardware tests.

We ruled out direct stick power from Port C for this build. The Tough rail readings exceeded the LED sheet’s 5.3 V absolute maximum, and the available combined port current is unconfirmed. Voltage at the LED pins was not measured. No direct-power trial or vehicle supply qualification has been performed.

## R32 instrument candidate

Coolant alternates with COLD or WARMING below 80 °C. Amber numerals start at 105 °C. Above or at 110 °C for more than five continuous seconds a pulsing red HOT alert takes over the driving screen. It clears below 107 °C on fresh evidence. Low and high ECU supply warnings use sustained measurements and ignore startup. These are project settings. They do not establish engine operating limits.

The R32 three-minute stationary session kept the first two minutes for RPM timing. Eligible later slots substituted an intake and ECU supply read at most once per second. R37 subsequently moved these reads between engine requests. Physical shift lights remain disabled. Fan reporting awaits a verified source.

An ideal offline schedule exercised 3,580 exchanges including 55 substitutions. Typed reply checks, gauge timing, missing data and recovery, logger tests and signed loopback passed. The R32 signed wireless installation was accepted. Eight passive USB checks and the on-screen listen-only indication passed. See the [R32 stationary result](RESULTS.md#r32-stationary-dashboard-check).

## Offline development after R32

The browser rehearsal starts in a passive state and requires fresh local confirmation. Reset, power loss and loss of supervision invalidate the current rehearsal. The adaptive layout removes stale speed immediately, switches to the engine view after three seconds and waits for 1.5 seconds of stable fixes before returning to the road view. The colour bar is illustrative. R32 required a laptop for commissioning. R38 subsequently demonstrated standalone operation. The host installer recognises R32 in maintenance mode and checks a proposed signed release against the current version before USB pairing.
