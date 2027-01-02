# Track

The device stores a point every 2 seconds for at least 12 hours, and a power cut loses at most the last 10 seconds (TT-14).

## Five points at a time

Flash is written in slots of 64 bytes, of which half is a checksum. One slot per point would need 1.4 MB for 12 hours. The device therefore keeps five points in memory and stores them together. That is 277 kB for 12 hours. What is lost in a cut is the part that was not stored yet.

| Bytes | Field |
| --- | --- |
| 0 | Marker, always `0x7A` |
| 1 | Layout version (high half, now 1) and kind: 1 start of a walk, 2 end, 3 points, 4 saved point, 5 estimated points, 6 messages of teammates |
| 2 | Bits 0 to 4: which points have a position. Bit 5: the clock was set. Bit 6: there is a compass direction |
| 3 | Number of points, 1 to 5 |
| 4-7 | Time of the first point in seconds since 1970, or since power-on if the clock was not set |
| 8-15 | Latitude and longitude of the first point that has a position, in millionths of a degree |
| 16-27 | For the other four points: the difference with it, 12 bits for each number |
| 28 | Steps since the slot before, at most 255 |
| 29 | Average compass direction, 256 steps for a full circle. For estimated points: the radius of the circle in steps of 5 m, rounded up |
| 30-31 | Number of the walk |
| 32-63 | SHA-256 of the previous slot's hash followed by bytes 0-31 |

Numbers are stored lowest byte first. A millionth of a degree is about 11 cm, far less than the error of GPS. In a slot for the start or end of a walk, bytes 8 to 15 hold the device number.

The time of a point follows from its place in the slot. A gap, a clock that was just set, or a point more than 227 m from the first one starts a new slot.

## Saved points

A saved point gets a slot of its own at once, so a power cut right after it does no harm. Byte 3 holds its number in this walk, from 1, and bytes 8 to 15 hold its place. Software that does not know this kind skips the slot, so the layout version stays 1.

## Estimated points

Points [without GPS](without-gps.md) get slots of their own kind, 5 (TT-10). A slot never mixes them with points from GPS. Byte 29 holds the largest radius of its points, and 255 stands for 1,275 m or more.

Software that does not know this kind skips the slot. The routes app draws these parts dashed since 2 January 2027. `tools/tracker.py` puts the points in the GPX file, each with a comment that gives the radius.

## Messages of teammates

Each message of a teammate that could be opened is stored with the walk: how strong it was, who sent it, from where, with which radio setting and power, and how many were missed (TT-18). Later this can teach a model how far the radios reach on which ground.

Messages get slots of kind 6, with one or two in each. A message waits for the next one, but no longer than the part of the track that is being gathered, so a power cut loses at most the last ten seconds here too. In a simulated hour with eight teammates, track and messages together filled the memory at a rate of 608 kB in 12 hours.

| Bytes | Field |
| --- | --- |
| 2 | Bits 0 to 4: how many messages, 1 or 2. Bit 5: the clock was set |
| 3 | Seconds from the first to the second |
| 4-7 | Time of the first |
| 8-18 | The first message |
| 19-29 | The second |
| 30-31 | Number of the walk |

One message takes 11 bytes:

| Bits | Field |
| --- | --- |
| 0-3 | Number of the sender in the team |
| 4-5 | Radio setting, as in the table of [team.md](team.md) |
| 6 | The sender's position is an estimate |
| 7 | There is a position of the sender in the message |
| 8-15 | Signal strength in dBm, without the minus sign |
| 16-23 | Strength above the noise in quarters of a decibel, with a sign. LoRa still works below zero |
| 24-30 | Messages of this sender that were lost since the one before, at most 126. 127 stands for not known, as in the first message after a restart and in pieces of a route |
| 31 | The radio could tell the strength |
| 32-36 | Power of the sender in dBm |
| 37-61 | Latitude in steps of 0.00001 degree from the south pole |
| 62-87 | Longitude in steps of 0.00001 degree from 180 degrees west |

The power is the one that belongs to the setting. A device whose battery is almost empty can send weaker, and the receiver does not know that.

`tools/tracker.py copy` writes these messages in a table next to the GPX file, with the distance to the sender when both positions are known.

## After a restart

The log in [device-kit](https://github.com/VMIGERJO/device-kit) finds the last whole slot and skips a half-written one. If the last walk has no end, the device goes on with it. It has to search for GPS again first, so the track also misses the time without power and the search.

## Positions that can't be right

`JumpCheck` refuses a position that is further from the last good one than 25 m plus 8 m for each second. The device then stores its own estimate, or on a board that can't make one, a point without a position. The limit grows with time, so a position that stays is believed after a while. A slow drift is not noticed.

## Known limits

- A full log refuses new points and keeps the old ones. Walks that were copied to a computer can be [erased](usb.md#ending-and-erasing).
- After a failed write the device tries once more. If the memory keeps failing, points are lost, and the screen says that the track is not being stored.
- The compass direction is stored as measured, without the correction for magnetic north.
- When GPS comes and goes every few seconds, each change starts a new slot, and the memory fills faster.
- After a restart the device reads the whole log. In the emulator that made the start about a second longer after a walk of 12 hours, and about 7 seconds with a full memory of 4 MB. A real flash chip can be slower.
