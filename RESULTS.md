# What has been demonstrated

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