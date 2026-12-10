# Future work — adaptive LoRa telemetry

**Proposal.** The current toolkit measures a link and lets an operator change settings. This experiment would let two STM32WL boards adapt automatically as a moving telemetry source enters and leaves coverage. Keep flight control, onboard logging and failsafes independent of this experimental link.

## What should the ground station know right now?

Let the operator rank signals, specify a desired update rate and set a maximum acceptable age. When capacity falls, reduce optional rates, omit lower-priority fields, and keep delivering recent essential state. Restore detail as capacity returns. Show explicitly when even the minimum service is impossible.

Illustrative starting preferences, subject to measured capacity

| Signal | Priority (1 highest) | Desired | Degraded service |
| --- | ---: | ---: | --- |
| Critical events | 1 | On change | Retain until acknowledged or expired |
| Position and fix quality | 1 | 10 Hz | 1 Hz |
| Battery voltage and vehicle status | 1 | 5 Hz | Every 2 s |
| Altitude and speed | 2 | 10 Hz | 1 Hz |
| Attitude | 3 | 20 Hz | Reduce to 0.5 Hz, then omit |
| Current, RPM and temperatures | 4 | 2–10 Hz | Optional |
| Raw sensors and diagnostics | 5 | As available | Log onboard |

A fault can temporarily promote a field. For example, send a low-voltage transition immediately even if routine battery samples are infrequent.

## Schedule measurements by freshness

Keep the newest timestamped value of each continuous signal. Replace stale samples while disconnected. Queue discrete events separately with IDs, expiry, duplicate suppression and bounded retries. On reconnection, send a fresh snapshot and outstanding alerts. Preserve full-rate history onboard.

Reserve room for sequence, time, field presence, authentication and link feedback. Use a versioned field bitmap and agreed units so omitted fields are distinguishable from zeros. Mark expired readings stale on the ground. Periodic acknowledgments can report a sequence bitmap so the sender can estimate the age of the last delivered value without waiting for a reply after every packet.

1. Reserve airtime for feedback and recovery. Pack urgent events and fields approaching hard freshness deadlines first.
2. Rank remaining fields by a starting heuristic, **importance weight × (estimated age / desired interval) ÷ incremental airtime**. Convert priority ranks to descending positive weights. Account for LoRa symbol rounding, using a positive minimum cost or bytes to break ties.
3. Bound starvation, report missed deadlines and skip optional fields when capacity runs out. Measure both median and tail age. A high packet count can still leave essential data stale.

This heuristic borrows the weighted age concept. Its behavior with shared packets and delayed feedback needs testing.

## Adapt the radio separately

Estimate delivery in each direction from sequence gaps, feedback age, SNR, RSSI and recent bursts of losses. Missing packets have unknown RSSI. The existing round-trip timeout alone cannot identify the failing direction.

Evaluate a small set of profiles using measured useful bytes delivered per second, including feedback, retries and turnaround. Check deadlines and permitted airtime before maximizing goodput. Compare payload lengths experimentally. Larger packets amortize overhead but cost more time per loss. With explicit headers a new telemetry frame can vary its length without renegotiating modulation. The existing range protocol assumes a configured probe size and needs a separate telemetry frame type.

| Candidate | SF | Bandwidth | Intended test |
| --- | ---: | ---: | --- |
| Fast | 7 | 500 kHz | Detailed telemetry |
| Intermediate | 7 | 250 kHz | Reduce optional traffic |
| Balanced | 7 | 125 kHz | Prioritize navigation and health |
| Weak | 9–10 | 125 kHz | Compact essential updates |
| Recovery candidate | 12 | 125 kHz | Test whether long airtime still meets recovery needs |

Start with coding rate 4/5. Test power and coding changes independently. Back off promptly on sustained loss, require stronger evidence before increasing speed and use separate thresholds plus a dwell time to prevent oscillation during short fades. Check regulatory limits for every profile.

Use one coordinator and extend the existing proposal, trial, verification and rollback exchange. Schedule a shared switch epoch. If feedback disappears entirely, both ends need an agreed rendezvous profile, complementary beacon/listen roles and overlapping windows tolerant of clock drift and unilateral resets. Test asymmetric failures and a lost final acknowledgment. Keep rapid automated trials in RAM. Persist a stable recovery configuration sparingly.

## Experiment plan

- Generate repeatable synthetic telemetry on one board. Display desired and delivered rates, age per field, packet composition, omissions, transitions and recovery time in the monitor.
- Measure packet delivery versus payload, modulation and power. Include feedback overhead. Repeat short fades, extended outages, power interruptions and antenna rotations. Existing field logs can replay missing intervals but cannot predict unmeasured profiles.
- Compare fixed settings, adaptive scheduling only, adaptive radio only and both together under the same conditions. Track useful bytes/s, critical deadline misses, 95th and 99th percentile age, longest outage, airtime and time to recover.
- Test optional MAVLink input and output after the synthetic baseline works. For future RTK tests, budget reverse-link correction traffic separately and record correction age and time with a fixed solution.
- Consider prediction only after a deterministic baseline and held-out field runs exist.

## Reading

- [Sandia, Adaptive Data Rate Techniques for Energy Constrained Ad Hoc LoRa Networks](https://www.osti.gov/servlets/purl/1781494) studies adaptation in ad hoc LoRa links.
- [M-SADR, mobile LoRa adaptation](https://onlinelibrary.wiley.com/doi/full/10.1002/dac.70222) discusses changing connectivity during motion.
- [Kadota et al., Scheduling Policies for Minimizing Age of Information](https://arxiv.org/abs/1801.01803) develops weighted freshness scheduling for unreliable channels.
- [Experimental Evaluation of the Packet Reception Performance of LoRa](https://www.mdpi.com/1424-8220/21/4/1071) investigates packet length and radio settings.
- [ArduPilot SiK telemetry](https://ardupilot.org/rover/docs/common-3dr-radio-advanced-configuration-and-technical-information.html), [MAVLink high latency](https://mavlink.io/en/services/high_latency.html) and [ExpressLRS dynamic power](https://www.expresslrs.org/software/dynamic-transmit-power/) illustrate stream throttling, compact status and feedback-driven power control.
