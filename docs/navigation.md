# Navigation

The device follows a route from my routes app, which plans walks on a laptop or phone, and warns when the wearer leaves it (TT-08). It also leads back to the start of the walk or to a saved point (TT-09).

## The route format

The device reads the JSON that the routes app already sends to watches, version 1.

| Field | Meaning | Used here |
| --- | --- | --- |
| `v` | Version of the format | Anything but 1 is refused |
| `pts` | Latitude and longitude in hundred-thousandths of a degree. The first pair is a place, each next pair the difference with the one before | Yes, at most 800 points |
| `cues` | Turns: number of the point, code of the turn, text | The number and the code |
| `err` | Metres that the shortened line may differ from the real path | Added to the warning limit |
| `name`, `id`, `dist`, `rural`, `rev` | For lists and maps on a watch | Skipped |

`ReadRoute` goes through the text once, in parts of 64 bytes, and needs hardly any memory besides the route itself. A text that is cut off, damaged or too long is refused, and then there is no route at all.

The route comes [over USB](usb.md) and is kept in flash.

## Following

Positions are turned into metres east and north of the start of the route, so distances need only simple arithmetic. Each second the device looks for the closest place on the line, from 50 m behind the last one to 250 m ahead. This way a route that crosses itself does not jump ahead.

The direction of walking helps to choose where a path is used twice. A part that runs the other way counts as 20 m further away. After 20 positions of walking against the line, the device searches the whole route. It needs that when it restarts on the way back of a route that goes out and back.

| Rule | Value |
| --- | --- |
| Warning | At the third position in a row that is more than 35 m plus `err` from the line |
| End of the warning | Within 20 m plus `err` |
| Without GPS | Both limits are larger by the radius of the circle around the estimate |
| Finished | 15 m before the end |
| Where the arrow points | 20 m ahead on the line, but not past the next turn. When off the route, the closest place on it |

The two limits for the warning keep it from flickering when GPS errors move the position around one of them.

A board with a compass compares it with the direction to walk in, after correcting it for magnetic north. The T-Echo Lite has none and takes the direction of the last 10 m from GPS, so its arrow disappears after 15 seconds of standing still.

## The way back

The way back is read from the track in flash, one slot at a time, so it works after a power cut too. A new position within 15 m of an earlier part of the line cuts off everything in between. That takes out loops and dead ends. At the end the line is turned around and followed like a route.

A track that does not fit in 800 points is thinned. Each piece remembers how far it may be from the points that were left out, and the largest of these goes into the warning limit. For a winding track of 45 km this is under 16 m.

A straight line back is the other choice. It ignores water, fences and private land.

Saved points are stored in the track. See [the track](track.md#saved-points).

## Memory

A route takes about 11 kB. The device holds two, the route and the way back, together about 23 kB. A test keeps it under 24 kB.

## Known limits

- The names of streets are not kept, so the screen can show "left in 80 m" without a street.
- Where the track has no positions, the way back is a straight line. Where it was [estimated](without-gps.md), the way back is as far off as the estimate.
- Two paths closer than 15 m to each other are taken for one. The way back may then cross what lies between them.
- Someone who loads a loop near its end is placed at its start, because both are the same place.
- How long a search or a way back takes on a chip is not measured.
