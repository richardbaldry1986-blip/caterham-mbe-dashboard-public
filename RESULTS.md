# What has been demonstrated

## R51 button mapping

The [R50 parked check](#r50-installation) showed that the button colours were reversed on the tested assembly. R51 corrects the shared input mapping. Blue now selects the dashboard layout or starts the parked preview. Red controls the elapsed timer or exits the preview. Combined gestures keep their original timing.

The new test simulated the two input pins independently. It caught the old reversal and passed on R51. All 97 controller scenarios passed offline, including both-button holds, a held switch at sleep entry, preview exit and startup. The application is 1,812,704 bytes, the same size as R50.

The R50 update handler staged the complete signed R51 application in simulated flash. A local installer simulation covered discovery, trip backup, one approval, restart confirmation and verification without resending. R50 remains installed. Physical button colours on R51, LED output and parked current still need confirmation.

## R50 installation

The direct upgrade from R48 completed on the bench. After local approval the dashboard restarted and confirmed the installed version, valid boot state and expected partition layout. The application matched the signed image and the bus was quiet. Vehicle operation and external light output remain unverified on R50.

In the parked preview with CAN off, covering and uncovering the ambient light sensor changed the displayed lux reading. Both buttons responded. On the tested unit red started the on-screen sweep and blue exited with a restart, opposite the displayed colours. Starting a sweep requires the hub to be ready. The external LED stick was disconnected.

## R50 installer review

The laptop now asks for a fresh scan if the dashboard saves a replacement pairing but the confirmation never arrives. In an offline test, the installer refused to send an update with the old pairing and accepted a new scan. Trip downloads use a separate pairing. The photo scanner can also use a local Python installation.

The signed R50 firmware is unchanged. Nineteen simulated controller scenarios passed. Additional checks showed the warning twice during two separate signal losses and cancelled a service gesture when bus traffic, a bus error or a USB connection interrupted the hold.

## R50 shift lights

**Offline coverage.** Both the R48 and R49 update handlers staged the complete R50 application in simulated flash. Tests covered the existing update protocol, the newer discovery route, one local approval, trial and rollback decisions, lost acknowledgements and read-only verification. The R48 route subsequently passed on hardware.

The parked preview uses a synthetic 10.4-second ramp with CAN off. The shift stick uses a PbHub on the same bus as the ambient sensor. The buttons keep their own port. Simulated output checks covered each step, bright and dim red pulses, sensor fallback, stale readings, warning priority and hub reconnection.

| Rising engine speed | Requested pattern |
| --- | --- |
| Below 5,000 rpm | Dark |
| 5,000 to 5,900 rpm | Seven greens build one by one |
| 6,000 to 6,375 rpm | Four ambers join the greens |
| 6,500 to 6,800 rpm | Three reds join the bar |
| 6,900 rpm | All 15 steady red |
| 7,000 rpm | All red pulsing twice per second |
| 7,100 to 7,300 rpm | All red pulsing three times per second |

The software requests darkness above the configured range, on invalid readings or when the engine reply is at least 100 ms old. The range describes a display pattern only. A separately powered stick can retain its last colour after a controller or cable failure. Live cues default off pending [physical checks](ROADMAP.md#shift-light-qualification).

## R49 wireless updates

**Signed intermediate build, superseded before installation.** R49 removed the separate test pages and simplified parked service. The laptop can locate the awake dashboard and save the previous trip before an update. One deliberate hold approves the signed image. The dashboard checks the trial automatically and the laptop verifies the retained release.

The R48 installer staged the entire R49 application in simulated flash. Tests covered interrupted uploads, rejected images, recovery, duplicate downloads and verification without resending. The R50 tests also exercised the R49 update path. These are host results.

## R49 and R50 comparison

| Measurement | R48 | R49 | R50 |
| --- | ---: | ---: | ---: |
| Application bytes | 1,823,328 | 1,809,088 | 1,812,704 |
| Update slot used | 54.55% | 54.13% | 54.23% |
| Compiled project lines | 6,036 | 5,492 | 5,746 |
| Static data and BSS bytes | 70,608 | 69,936 | 70,048 |
| Instruction RAM text bytes | 119,620 | 119,620 | 119,620 |

R49 saved 14,240 application bytes. The R50 lighting work added 3,616 bytes, leaving the application 10,624 bytes smaller than R48. Line counts exclude generated assets, tooling and tests. These measurements cannot establish battery life or runtime memory use.

Each candidate replayed 18,872 recorded exchanges. In separate three-hour simulations each completed 216,000 engine reads and 10,800 auxiliary reads. Trip export preserved the original recording version. The proposed full-journey format and CSV converter have only been exercised offline. The firmware still saves an internal summary with recent samples.

## R48 installation

On 30 December 2026 the operator accepted a signed Wi-Fi upgrade directly from R46 to R48. The dashboard restarted and confirmed the intended application, valid boot state, expected partition layout and quiet startup. The operator also saw the passive service screen after connecting a USB host on the temporary assembly.

This verifies installation and access to the service controls. AUTO enrolment, button operation, wake after parking, current draw and driving behaviour remain open on R48. The earlier stationary and power results below belong to the named releases.

## R48 architecture review

**Review complete.** R48 removed 267 project lines from the live build (4.24%) and reduced application size by 2,752 bytes (0.15%) against R47. Static data fell by 48 bytes and instruction RAM grew by 12 bytes. The application uses 54.55% of its slot. These measurements describe the linked builds. Runtime memory, CPU load and energy savings have yet to be measured.

R48 preserves the fixed polling grid, one read at a time and automatic recovery when a reply can be attributed. A normal Stop now shows Stopped. If an automatic save fails, a fresh hold can retry it and return to standby. A stuck button no longer holds the dashboard awake indefinitely. The speed layout also stays stable when the reader resets its elapsed time on long drives.

| Measurement | R47 | R48 |
| --- | ---: | ---: |
| Application bytes | 1,826,080 | 1,823,328 |
| Static data and BSS bytes | 70,656 | 70,608 |
| Instruction RAM text bytes | 119,608 | 119,620 |
| Project lines included by the build | 6,303 | 6,036 |
| Four core communications headers, lines | 656 | 643 |

The source count uses compiler dependencies and excludes generated assets, tooling and tests. Removing the simulator dependency while keeping shared throttle scaling accounts for 234 of the 267 lines. The simulator remains available. The [speed display](R9/workshop/mini_drive.hpp) reads a smaller snapshot and checks both packet and fix age. A host comparison measured 16 bytes per snapshot versus 200. A coolant-only change required two panel snapshots instead of 92.

Over three simulated hours, the reader completed 216,000 engine reads and 10,800 intake and supply reads. A separate run using recorded exchange costs and injected scheduling delays had a longest engine reply gap of 56.704 ms. Offline checks covered stale readings, interruptions, button gestures, storage failure, trial acceptance, rollback decisions and a signed transfer over loopback. The R46 staging code accepted all 1,823,328 bytes in simulated flash. Vehicle timing, power consumption and button operation remain unmeasured on R48.

## R47 driver controls

R47 was the signed comparison build. The application used 1,826,080 bytes. Offline simulations covered parked sleep, CAN wake, protected touch input and the change between driving and service controls. The package passed local verification. The device skipped R47 and received these controls in R48.

With AUTO enabled for the image, the screen stays dark while parked. ECU activity brings up the artwork during passive qualification. The driver can switch between the engine and speed views. During a run, holding both buttons for 1.5 seconds toggles touch lock. While parked on a quiet bus, holding both for five seconds opens service mode. A gesture belongs to one mode and requires a release before the next action.

The shared button handler consumes a two-button press once. The following excerpt runs after debouncing and checking the operating mode.

```cpp
if(pins==3){
    if(mode==Context::Live && held>=1500){consumed=true;return Action::Touch;}
    if(mode==Context::Park && quiet && held>=5000){consumed=true;return Action::Service;}
}
```

Review identified three edge cases. An automatic save failure could leave the retry action unavailable, a held red button could delay sleep indefinitely, and a deliberate stop could display a signal-loss message. These findings came from code review, with no vehicle run on R47.

## R46 installation

A single paired Wi-Fi transfer upgraded R45 to R46. After the trial was accepted, the dashboard confirmed a valid boot, matching application digest, expected partition and quiet startup. That check does not establish vehicle operation or power consumption.

The offline checks covered a dark restart after a successful save, startup artwork during passive qualification, earlier light sleep and restoration of the power controller settings. The display clears invalid readings immediately. In AUTO it can show an amber prompt during bus silence because key-off and cable loss can look alike. Recent GPS motion and a latched heat warning retain priority.

## R45 parked observations

The display woke at key-on. The measured 12 V branch drew 76 mA with the screen on, 43 mA with it black and 35 mA after five minutes. These are individual readings on R45. The wake source and average parked draw remain unknown.

## R43 standalone operation

Two stationary starts produced a single saved trip with 1,219 fresh engine replies. Acquisition recovered after an interruption between starts. The largest gap was about 650 ms. The final stop returned to listen-only. Temperature steps at zero RPM prompted a change to hide stopped coolant readings while preserving genuine heat warnings.

## R40 to R42 standalone results

R40 saved a trip that was retrieved over Wi-Fi. R41 recorded 1,917 fresh engine replies and 96 auxiliary replies in 95.85 seconds. Its saved snapshots included fresh intake and supply readings above 1,800 RPM.

R42 recorded 3,035 fresh engine replies and 152 auxiliary replies in 151.75 seconds. The largest engine reply gap was 50.876 ms. The trip ended with a manual stop and passive return. The authenticated download included the summary and all 120 retained snapshots.

## R39 installation and offline results

The installer received both staging and approval acknowledgements. After restart the dashboard reported a valid image, a working display buffer and Wi-Fi off. Ten consecutive passive reports confirmed no received frames or start offers. The dashboard also stored and verified its quiet startup check. R39 required a manual start.

R39 removed the idle restriction on intake temperature and ECU supply. The reader can use a spare slot once per second after a fresh nonzero RPM reply. A three-hour simulation delivered 216,000 engine replies and 10,800 auxiliary replies. A separate simulation using earlier exchange timings and added scheduling delay produced a maximum gap of 56.7 ms between engine replies. During the subsequent stationary run, uncertain transmission status stopped the reader at idle. Later releases recover when a reply can still be attributed reliably.

## R38 standalone observation

The dashboard ran without a laptop. The display followed throttle changes above 2,500 RPM and back to idle. The rate label showed 19.9 to 20.0 Hz in sampled frames. These observations cannot establish the timing of every transaction. The previous idle restriction caused intake and supply values to disappear. Manual Stop cleared the readings and returned the display to listen-only.

A later save attempt failed, so there is no verified trip export for this run. The storage failure and a separate sequence of USB resets during maintenance remain unexplained.

## R37 stationary measurements

The reader scheduled a combined RPM, coolant and throttle request every 50 ms. It placed slower reads between those requests. The three-minute stationary log recorded the following results.

| Measurement | Result |
| --- | ---: |
| Matched engine replies | 3,600 |
| Additional intake and supply replies | 170 |
| Engine reply rate | 20.0 Hz |
| Gap between engine replies, 95th percentile | 50.36 ms |
| Longest gap | 51.01 ms |
| Interrupted polls | 0 |

The dashboard returned to listen-only. A brief red display flash was reported. The log cannot establish its cause. Reply timing does not measure the ECU's internal refresh rate or the latency of physical lights.

## R18 • stationary vehicle baseline
The dashboard achieved 60 seconds of continuous live data (M3) and completed the timed 15-minute profile (M5). The first uninterrupted span lasted 847.24 seconds. The full result includes a recovered interruption.

| Measurement | Result |
|---|---:|
| Matched replies | 15,778 of 15,778 |
| Measured acquisition span | 898.942 s |
| Mean rate | 17.551 Hz |
| Time targeting 15 or 20 Hz | 95.7% |
| Reply interval, 95th percentile | 67.4 ms |
| Maximum reply interval | 105.1 ms |
| Coolant | 85.1–104.5 °C |
| Throttle voltage | 0.376–0.381 V |
| Engine speed | 932–1,341 rpm |

Controller retirement and listen-only return were verified. Sixteen later observations occurred after the passive return and were assessed separately. These timings come from paired device records. They do not measure LCD latency.

## R29 • indoor hardware
With OBD disconnected, USB readback matched all 1,781,008 application bytes. The first boot produced 20 quiet passive observations. RaceBox reception reached 106 packets with no rejects and no indoor GPS fix.

A single tap on the visible Wi-Fi control entered the CAN-off workshop. The device rejoined the saved network. A paired laptop retrieved the existing 13-row RaceBox CSV byte for byte. After a normal restart Wi-Fi was off, the button returned and 25 passive observations were quiet. The second boot reached 125 packets with no rejects.

## R29 • offline checks
Simulated touch and controller states exercised 512 eligibility combinations, pre-held touch, dragging, queued USB, late CAN activity and retirement failures. These checks do not establish live ECU performance.

## R32 stationary dashboard check

The three-minute profile completed with 3,094 matched replies from 3,094 attempts. These included 56 intake and supply replies. The operator reported normal vehicle and display behaviour. The controller retired and verified listen-only before 18 subsequent passive events. The first matched the earlier passive pattern.

RPM delivery averaged 16.61 Hz in the first two minutes before auxiliary polling. The longest gap in that phase was 105.4 ms. Live shift lights remain disabled pending timing validation.

## R33 offline checks

The dashboard passed offline checks for automatic GPS and RPM layout changes, estimated throttle, parked recording controls and simulated shift cues. The firmware and logger agreed on all 3,094 polling decisions when replaying the previous run's exchange costs and delays. This comparison does not establish an in-car rate. The published review source remains a historical snapshot.

## R33 indoor installation

The wireless installer received the staging acknowledgement only. After a USB restart, the dashboard reported a valid R33 image and eight consecutive quiet passive observations. Vehicle performance remains unverified on this revision.

## R33 indoor recorder check

The dashboard enabled the recorder and confirmed it remained enabled after Bluetooth reconnection. The stream ran at about 25 Hz with zero rejects in 7,021 packets. There was no GPS fix. The touchscreen Stop attempt left the recorder enabled. A separate laptop client stopped it and verified idle with unchanged settings. The R34 check below resolved the indoor Stop issue.

## R34 offline recorder checks

The candidate selects Stop once after a two-second hold. Offline tests covered reconnection, early release, a continued hold, delayed processing and missing replies. The dashboard checks the recorder state after Stop. Physical results follow below.

## R34 indoor result

The signed wireless update passed eight passive startup checks. With CAN off, the Mini S accepted Start, remained enabled across reconnection and returned to idle after one two-second Stop hold. Both commands were acknowledged. The dashboard counted 1,767 packets with zero rejects. A separate read-only check confirmed idle and unchanged recording settings. This verifies indoor control only. GPS recording and vehicle performance remain untested on this revision.

## R35 offline work

R35 supports a saved-network trial initiated by a trusted USB laptop, with one confirmation on the new display. Offline checks covered image selection, pairing, signed transfers and rollback requests. The first assisted transfer followed with R36.

A separate 320 by 240 track display study explores pit selection, driving views, lap timing, warning priority and a large RPM view without GPS. The study uses simulated data.

## R35 installation

The signed wireless installation used the previous installer. After trial confirmation, the dashboard reported a valid image, a ready display buffer and eight consecutive quiet passive checks. No vehicle session was run.

## Hold feedback preview

The R36 prototype added visible progress during touchscreen holds. Simulated recorder checks covered touch detection, progress, cancellation and release. Hardware verification remains pending.

## R36 offline display checks

The signed candidate combines touchscreen hold feedback with steadier whole-mph digits in both GPS views. Regular speed decisions are capped at 10 Hz with a 0.7 mph threshold. Raw GPS data remains unchanged. A simulated 25 Hz cruise trace produced zero digit changes instead of 181 in ten seconds. During simulated acceleration at 10 mph/s the maximum difference from the latest input was 1.2 mph. Loss of fix cleared the digits and recovery restored them. Hardware verification is pending.

## R36 indoor installation

The assisted wireless installer received the staging reply but missed the final acknowledgement. USB independently confirmed a retained valid image beyond the trial window, a ready display and ten quiet passive observations. No repeat transfer or vehicle session was needed for this check. Speed smoothing in motion remains unverified.

## Offline driving layouts

A laptop simulation now covers Road, Track and a larger RPM view without a GPS receiver. Browser checks passed for a proposed two-button touch lock, simulated rain taps, GPS loss and recovery, critical heat and shift cues. Lap times and readings are synthetic. No physical buttons or vehicle were used. R36 remains unchanged.

## Driver-initiated track rehearsal

The laptop simulator now runs from Road through layout selection, simulated recording, session results and return to the pits. Arrival alone never switches mode. Offline browser checks covered manual selection, an untimed session, touch locking, interrupted laps, stop confirmation and cancellation. Only valid completed laps count towards the best time. These are scripted examples with no connected hardware or live timing. The installed firmware is unchanged.

## Radiator fan indicator study

The white fan symbol passed offline checks in three simulated layouts. A separate comparison of two distinct recording histories matched all 22,453 labelled samples of a fan relay command, including one on/off cycle. This verifies interpretation of the recorded command only. Physical fan operation and live dashboard acquisition remain unverified. The simulator uses an illustrative temperature cycle. Installed firmware is unchanged.

## Track timing and camera cue rehearsal

Offline browser checks passed for the shorter two-button journey, five track views, five-second lap comparison and a countdown that leaves recording active at zero. A one-second visual marker showed a simulated recording offset at normal playback speed. Camera visibility and synchronisation with real data remain untested. No hardware or firmware changes.
