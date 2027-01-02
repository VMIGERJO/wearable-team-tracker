# The team

Up to nine devices share their positions by LoRa radio, without a phone network (TT-01 to TT-04). Each knows the last position of the eight others, with its age, distance and direction. The code is in `core/src/team.cpp` and the files that it uses. What happens when messages get lost is in [lost messages](losses.md).

## Taking turns

Two messages at the same time destroy each other. Time is therefore divided in rounds of 10 seconds. Each member has one second of a round, by its number in the team, and sends in the middle of it. The tenth second is for pieces of a route. Rounds are numbered from 0 to 23, and each message says in which one it was sent.

- GPS gives all devices the same second. A receiver has a pin that changes at each whole second, and `SecondPulse` reads the moment it did.
- A device that had GPS in the last ten minutes goes by its own crystal since then. After that, it follows a teammate that does have GPS, from the moment a message came in.
- Without GPS in the whole team, everyone follows the member with the lowest number.
- The longest message takes 0.62 seconds, so two clocks may be 0.38 seconds apart before messages touch.

## How often

| Who | Sends | Limit of TT-03 |
| --- | --- | --- |
| Moving: 25 m or 20 steps since the last message | Every 50 seconds | 60 seconds |
| Still | Every 280 seconds | 5 minutes |
| Everyone, in the first two rounds of every 24 | In both, so every 4 minutes | |
| Calling for help, not confirmed yet | Every 10 seconds while airtime is saved up, then about every 40 | |

## Airtime

The radio is designed with reference to EN 300 220-2 V3.3.1 (2025). In the band from 868.0 to 868.6 MHz a device may send 1% of the time, 36 seconds in an hour. A message of 50 bytes takes 329 ms at spreading factor 9 and a bandwidth of 125 kHz. The band from 869.40 to 869.65 MHz allows 10% and more power. A team uses it when it needs more reach, and for routes.

`DutyCycle` of device-kit counts the airtime, for each band apart. It saves up at most a quarter of what an hour allows, which is 9 seconds in the first band, and adds ¾ of what the band allows. Every window of an hour then stays below the limit. A call for help may use all that is saved. A device starts with nothing saved, because it does not know what it sent before the power cut. That makes the first message wait for about 44 seconds.

## What travels

| Bytes | Contents | Hidden |
| --- | --- | --- |
| 0 | Kind of message: 5 for a position and 6 for a piece of a route (4 bits), number of the sender (4 bits) | No |
| 1 to 3 | Part of the number of the chip | No |
| 4 and 5 | Session: how often this device started with this key | No |
| 6 to 8 | Number of the message in the session | No |
| 9 to 16 | Latitude and longitude, in 1e-7 of a degree | Yes |
| 17 and 18 | For a position from GPS, its age in seconds. For an [estimate](without-gps.md), the highest bit is 1 and the rest is the radius of its circle in metres. An estimate is always of this moment | Yes |
| 19 and 20 | State of the call for help (2 bits), how sure the clock is (2 bits), number of the call (12 bits) | Yes |
| 21 and 22 | Who and which call this confirms (4 and 12 bits) | Yes |
| 23 | Count of the position messages, which shows how many were missed | Yes |
| 24 | How many times the team chose a radio setting | Yes |
| 25 | The chosen setting (2 bits), whether the sender misses messages (1 bit), number of the round (5 bits) | Yes |
| 26 to 33 | The two positions before this one, 4 bytes each: how far north and east in 1e-5 of a degree (12 bits each), how much older in steps of 4 seconds (7 bits), and whether it was an estimate (1 bit) | Yes |
| 34 to 49 | Tag of AES-256-GCM | |

The team has one key. The first nine bytes are also the nonce, the number that may be used only once with a key. The session is stored in flash before it is used. Two devices that got the same number by mistake still differ in the bytes of the chip.

A receiver refuses a message with a wrong tag, and one with a number that is not higher than the last one of that sender. That last number is stored in flash before the message is used, so a recorded message is refused after a restart too. `TeamMemory` adds records of 16 bytes to one sector, and erases the other one before it changes over.

## Calling for help

Holding the SOS button for 3 seconds starts a call. A contact that lets go for less than 0.15 seconds still counts as held. The message has the last known position and its age, or an estimate with its circle, so it also works without GPS. The device repeats it in every turn until a teammate confirms.

The device of the teammate confirms by itself, in its next turn. **It means that the message arrived, and nobody may have looked at it yet.** Each call has a number, so an old confirmation does not stop a new call. Confirming always leaves enough airtime for a call of one's own.

The call goes on after a power cut. A second hold of 3 seconds ends it, and the next messages tell the others. A call that is no longer heard stays in their lists until it is ended.

## Setting up a team

A computer gives every device the same names and key, and its own number, over the USB cable. It makes a new key each time and does not keep it. `SafeStore` keeps the names together with the number of their key, so a power cut leaves the old team, the new one or none. The key cannot be read back.

The [tracker app](https://teamtracker.jordivanmigerode.be) does this, and so does `tools/tracker.py team Anna Bram Cleo`. The messages are in [exchange over USB](usb.md).

## The simulated radio

`SimulatedNet` joins any number of radios with one clock. A message is lost when the receiver is too far away, listens to another setting, was sending itself, or hears two messages at once. A share of the messages can be lost at random. The usual setting reaches 3 km, which is an assumption. [Lost messages](losses.md) tells how the other settings compare. Hills, houses and bodies are in it only as chance: the strength of a signal can differ from one message to the next.

`SimulatedMember` is a walker with a device of its own: flash, a crystal that runs up to 20 millionths fast or slow, and the team code of this project.

## Known limits

- Anyone with a receiver can see who sends, and when. Only the contents are hidden.
- A message that someone holds back and sends later for the first time counts as new, with a wrong age.
- After a restart the list of positions is empty until the others are heard again.
- After power-on nothing goes out for about 44 seconds, and that includes a call for help.
- Someone who leaves the team, or loses a device, has the key. Everyone then needs a new setup.
- In a team where nobody has had GPS yet, two devices can keep sending at the same time until one of them hears a third.
- A device can start 65,535 times with one key.
- The drivers for the radio and the GPS pulse have only been tried with simulated chips.
