# What has been demonstrated

## R39 installation and offline results

The installer received both staging and approval acknowledgements. After restart the dashboard reported a valid image, a working display buffer and Wi-Fi off. Ten consecutive passive reports confirmed no received frames or start offers. The dashboard also stored and verified its quiet startup check. Each session still requires a manual start.

R39 removed the idle restriction on intake temperature and ECU supply. The reader can use a spare slot once per second after a fresh nonzero RPM reply. A three-hour simulation delivered 216,000 engine replies and 10,800 auxiliary replies. A separate simulation using earlier exchange timings and added scheduling delay produced a maximum gap of 56.7 ms between engine replies. R39 awaits a stationary vehicle check.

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

The next offline candidate adds visible progress during touchscreen holds. Simulated recorder checks covered touch detection, progress, cancellation and release. Hardware verification remains pending.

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
