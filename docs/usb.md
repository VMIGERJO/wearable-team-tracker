# Exchange over USB

Routes go to the device and walks come back over the USB cable (TT-13). The routes app does this with Web Serial, a function of the browser for serial ports: **Setup** connects and erases the device, **Routes** chooses its route, and **Activities** gets the walks. `tools/tracker.py` does the same with GPX files, for browsers without it. A team is set up and read over the same cable, by the [tracker app](https://teamtracker.jordivanmigerode.be) and the same Python tool (TT-01).

The computer asks and the device answers, one message at a time. Every question can be asked again. After a pulled cable the computer goes on with the next slot or byte that it misses, and the device needs no clean-up.

## Frames

A serial port is a stream of bytes, without a mark for where a message starts. Each message is sent like this:

1. Behind the message comes its CRC-32, the checksum of zip files.
2. COBS (consistent overhead byte stuffing) takes out the zeros. The data is cut at each zero, and each block starts with the distance to the next one. A block of 254 bytes without a zero starts with 255.
3. A zero stands before and after the frame.

The message `01 07` becomes `00 07 01 07 1D B6 A6 C6 00`. Frames that are damaged are dropped, and the computer asks again when no answer comes. A message has at most 1,100 bytes.

## Messages

The first byte of a message is its code and the second a number that the reply repeats. The code of a reply is that of the question plus 128. All numbers are stored lowest byte first. `u32` is a number of 32 bits.

| Code | Question | Data | Reply |
| --- | --- | --- | --- |
| 1 | Hello | | Version `u8` (now 1), recording `u8`, number of the last walk `u16`, device number `u64`, slots in use `u32`, slots in all `u32`, size and CRC-32 of the stored route `u32` `u32`, room for a route `u32` |
| 2 | Walks | First slot `u32` | Slot to ask for next or 0 `u32`, then 20 bytes for each walk |
| 3 | Slots | First slot `u32`, the slot after the last `u32` | Slot to ask for next `u32`, then up to 32 slots of 32 bytes |
| 4 | Begin a route | Size `u32`, CRC-32 `u32` | Bytes that are here already `u32` |
| 5 | Part of a route | Offset `u32`, bytes | Bytes that are here now `u32` |
| 6 | End the walk | Its number `u32` | |
| 7 | Erase all walks | Slots in use `u32`, number of the last walk `u32` | |
| 8 | Set up a team | Own number `u8`, key of 32 bytes, number of members `u8`, then for each name its length `u8` and its bytes in UTF-8 | |
| 9 | Team | | Own number `u8`, number of members `u8`, who confirmed the own call or 0 `u8`, how sure the clock is `u8`, then the members |

A walk in the list has: number `u16`, flags `u8` (1: it has ended, 2: the clock was set at the start), an unused byte, first slot `u32`, the slot after the last `u32`, time of the first slot `u32`, whole slots `u32`. The last number tells the computer how many slots it has to receive.

A member in the reply to 9 has: flags `u8` (1: it was heard, 2: it has a position, 4: that is an estimate), call for help `u8` (0 none, 1 calling, 2 confirmed, 3 ended), seconds since it was heard `u32`, age of the position in seconds `u32`, latitude and longitude in 1e-7 of a degree `i32` `i32`, radius of the circle around an estimate in metres `u16`, then the length of the name `u8` and its bytes. The connected device is in the list too. Both numbers are 0 when it is in no team. A team has 2 to 9 members, and a name 1 to 12 bytes. [The team](team.md) explains the rest.

A slot is described in [the track](track.md). Its second half, the hash, is checked on the device and not sent.

Code 255 is a refusal, with a reason:

| Reason | Meaning |
| --- | --- |
| 1 | Unknown message, or a wrong size |
| 2 | The flash reported an error |
| 3 | Something was recorded since, or is being recorded |
| 4 | The route does not fit |
| 5 | The route arrived damaged. Begin again |
| 6 | The text is no route. The stored one stays |
| 7 | This is no team. The one before stays |

## Keeping the route

The text of the route is stored as the routes app wrote it, in flash with two halves. A new route goes to the half that is not in use. Its header is written last, so after a power cut there is either the old route or the new one. After a restart the device loads the route and finds its place on it again.

Two halves of 36 kB are enough for the longest route that the app makes: 800 points, and 400 turns with texts of 48 characters. The text is read in parts of 64 bytes, so it is never in memory as a whole.

## Ending and erasing

A walk can be erased only after it has ended, and only when the log is as the computer saw it. Otherwise the device refuses. Erasing removes all walks at once.

Before erasing, the device stores the number of the last walk in two sectors of their own. Without that, a power cut halfway could leave a walk without its end, and the device would go on with it under a number that was copied already. At the next start it finishes the erase. The next walk gets the next number.

A full log has no room for the mark that ends a walk. The walk then ends without one, so that it can still be erased.

After a walk was ended over USB, a new one starts when no message has come for 60 seconds.

## Storing a walk once

The computer gives each walk an identity: the SHA-256 of the device number and all its slots. The same walk always gets the same one, so a second copy changes nothing. The routes app uses the first 16 bytes as an id, and the Python tool the first 4 in the name of the file.

## Known limits

- The device holds one route.
- The unfinished part of a route stays through a pulled cable, and is lost in a power cut. Sending it again starts at the beginning.
- Erasing 1 MB of flash can take tens of seconds on a real chip. The device records nothing meanwhile.
- Speed over a real cable is not measured.
