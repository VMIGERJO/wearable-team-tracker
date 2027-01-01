# Lost messages

A radio message can get lost through distance, a hill, a body in the way, or another sender. The devices handle that in three ways. A later message repeats the last positions, the team can change to a setting with more reach, and a route comes with spare pieces.

## Positions again (TT-06)

Each position message also has the two positions that were sent before it, in 4 bytes each. Nobody has to ask for a lost one. The message has a count as well, so the receiver knows how many it missed and which positions to fill in.

If 30% of the messages get lost at random, 2.7% of the positions (0.3³) are lost three times in a row, and never arrive.

## Radio settings (TT-05)

| | Setting | Frequency | Power | Spreading factor | Reach in the simulation |
| --- | --- | --- | --- | --- | --- |
| 0 | Usual | 868.3 MHz | 14 dBm (25 mW) | 9 | 3.0 km |
| 1 | Strong | 869.525 MHz | 22 dBm (158 mW) | 9 | 5.1 km |
| 2 | Far | 869.525 MHz | 22 dBm (158 mW) | 10 | 6.0 km |
| 3 | For pieces of a route | 869.525 MHz | 22 dBm (158 mW) | 7 | 3.6 km |

LoRa sends each symbol as a slow sweep over the band. One step of the spreading factor makes the sweep twice as long, and a signal can then be about 2.6 dB weaker. The [SX1262](https://www.farnell.com/datasheets/2801230.pdf) radio chip can send at up to 22 dBm. At factor 11 a message no longer fits in a turn of one second.

The limits are from [decision (EU) 2025/105](https://eur-lex.europa.eu/eli/dec_impl/2025/105/oj), and the design is made with reference to [EN 300 220-2 V3.3.1](https://www.etsi.org/deliver/etsi_en/300200_300299/30022002/03.03.01_30/en_30022002v030301va.pdf):

- 868.0 to 868.6 MHz: 25 mW and 1% of the time
- 869.40 to 869.65 MHz: 500 mW and 10% of the time

Both are for what leaves the antenna. An antenna that bundles the signal needs less power from the chip.

### How a team changes without a leader

A device that changes alone no longer hears the others. There is no leader, because that one could be out of reach or switched off.

1. A device that misses four of the last ten messages of one teammate proposes the next setting. Its messages carry the setting with a number that is one higher.
2. Whoever hears a higher number takes it over and repeats it. When two devices propose at the same time, the setting with more reach wins.
3. In the first two rounds of every 24, so 20 seconds of every four minutes, everyone uses the far setting and everyone sends. These are the common rounds.
4. Right after them, everyone starts the new setting.

A device that missed the change hears it in the next common rounds, also when it was out of reach or switched off. A device that doesn't know the time yet listens for 75 seconds on the usual setting, and then waits on the far one.

After half an hour in which nobody missed much, the team tries a setting with less reach. If that goes wrong, it waits twice as long before the next try, up to four hours.

## A route by radio (TT-07)

The sender cuts the stored route into pieces of 160 bytes, at most 64 of them, and calculates spare pieces: one for every two, and three more. Any set of pieces is enough once there are as many as the route was cut into. The calculation is a Reed-Solomon code with a Cauchy matrix, a method that disks and satellite links use as well.

One piece goes out in the tenth second of each round, so a route of 1 kB takes about two minutes and the longest one 17. Anyone who wants to share a route first waits until no piece was heard for some rounds. Positions and calls keep their own seconds, and pieces leave 5 seconds of airtime for them.

The receiver keeps the pieces in memory and checks the whole route with a checksum. The route it is following stays as it is, and the wearer decides about the new one. There is no screen or button for that yet.

## What the settings give

`build/compare_settings` lets eight devices walk for four hours, five times, with each setting and with a team that changes. "Spread out" is a usual reach of 400 m on a path that is almost 1 km across, in which the strength of each signal varies by 6 dB. These are simulated numbers, so they only compare the settings with each other.

| Conditions | Setting | Messages lost | Positions missing after repair | Airtime in the 1% band | Airtime in the 10% band | Radiated |
| --- | --- | --- | --- | --- | --- | --- |
| Everyone in reach | Usual | 0.0% | 0.0% | 23.6 s/h | 0.0 s/h | 0.6 J/h |
| Everyone in reach | Strong | 0.0% | 0.0% | 0.0 s/h | 23.7 s/h | 3.8 J/h |
| Everyone in reach | Far | 0.0% | 0.0% | 0.0 s/h | 44.4 s/h | 7.0 J/h |
| Everyone in reach | Changes | 0.0% | 0.0% | 19.7 s/h | 18.3 s/h | 3.4 J/h |
| 30% lost at random | Usual | 30.0% | 2.7% | 23.6 s/h | 0.0 s/h | 0.6 J/h |
| 30% lost at random | Strong | 30.0% | 2.7% | 0.0 s/h | 23.7 s/h | 3.8 J/h |
| 30% lost at random | Far | 30.0% | 2.7% | 0.0 s/h | 44.4 s/h | 7.0 J/h |
| 30% lost at random | Changes | 30.3% | 2.8% | 0.6 s/h | 53.7 s/h | 8.5 J/h |
| Spread out | Usual | 51.0% | 28.5% | 23.6 s/h | 0.0 s/h | 0.6 J/h |
| Spread out | Strong | 19.8% | 3.7% | 0.0 s/h | 23.7 s/h | 3.8 J/h |
| Spread out | Far | 12.2% | 1.3% | 0.0 s/h | 44.4 s/h | 7.0 J/h |
| Spread out | Changes | 12.8% | 1.4% | 0.3 s/h | 54.2 s/h | 8.6 J/h |
| Spread out for one hour of four | Usual | 13.3% | 7.0% | 23.6 s/h | 0.0 s/h | 0.6 J/h |
| Spread out for one hour of four | Strong | 4.9% | 0.7% | 0.0 s/h | 23.7 s/h | 3.8 J/h |
| Spread out for one hour of four | Far | 3.0% | 0.3% | 0.0 s/h | 44.4 s/h | 7.0 J/h |
| Spread out for one hour of four | Changes | 3.6% | 0.5% | 9.5 s/h | 34.6 s/h | 5.7 J/h |

- Changing is a lot better than keeping the usual setting when the team is spread out. 1.4% of the positions are missing instead of 28.5%.
- Keeping the strong setting does nearly as well (3.7%), and sends less than half as long. It is the better choice when losses are the normal case.
- Random losses have nothing to do with reach. The team still moves to the far setting, and radiates 14 times as much energy without losing fewer. A radio also measures how strong a signal arrives, and the devices could use that to tell the two cases apart.
- The common rounds cost airtime as well. A team in which nothing gets lost sends almost as long in them as it does in the rest of the time.

## Known limits

- The reach of each setting follows from a formula with two assumptions: the usual setting reaches 3 km, and a signal loses 35 dB for each tenfold distance.
- The chosen setting is not stored. A device that restarts uses the usual one until the next common rounds, which can take four minutes.
- Two people who can't hear each other can share a route at the same time. Their pieces then collide for whoever is between them.
- A route that came by radio is gone after a power cut, until someone sends it again.
