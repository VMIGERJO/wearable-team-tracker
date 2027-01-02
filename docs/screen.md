# The screen and the buttons

The T-Beam Supreme has a small OLED of 128 by 64 dots, whose dots give light. The T-Echo Lite has e-paper of 176 by 192 dots, which keeps its picture without power and needs a few seconds for a new one. Both show the same pages, drawn by `Pages` in `core`. These pictures come from the code, with a simulated walk and team:

![Seven pages on both screens](images/screens.png)

`show_screens` draws them again after a change.

## What is missing

For the first 12 seconds after power-on the screen names each part that the board doesn't have or that doesn't answer, and what that means for the wearer (TT-16). "No compass" is a board without one, and "Compass broken" one where the chip gave no answer. The rest keeps working. The page "Device" shows the same later, with the battery and the memory.

## The pages

A short press goes to the next page. Holding the button for about a second does what the page offers.

| Page | Holding the button |
| --- | --- |
| Route or way back, with an arrow | Stops guiding, or begins the route again |
| Teammates: distance, direction and age of the position (TT-01) | |
| A route from a teammate, if there is one | Takes it over and follows it |
| Walk: steps and activity | Saves this place |
| Back to the start | Goes back along the track (TT-09) |
| Back to the last saved place, if there is one | Goes back along the track |
| Share the route | Sends it to the team (TT-07) |
| Compass | Measures its correction |
| Device | |

A warning comes in front of these until a press closes it: leaving the route, a teammate who calls for help, the answer to the wearer's own call, and a full memory.

## Saving the battery

The OLED goes dark 30 seconds after the last press and lights up for a press or a warning (TT-17). The first press on a dark screen only lights it. E-paper is never dark. It is drawn again at once after a press or a warning, every 20 seconds while guiding, and otherwise once a minute.

## One button for two things

The T-Echo Lite has one button. Three seconds means SOS (TT-04), so a press that is longer than 2.5 seconds does nothing else. From 0.7 seconds on the bottom line says that holding on leads to SOS.

## The compass has to be set

Magnets and metal in the device pull the compass aside by the same amount in each direction of the device. The wearer turns the device slowly in all directions. All measurements then lie on a ball, and the distance from its middle to zero is the correction. The result is stored. It is refused when the measurements don't fit on a ball, as happens close to a car. Until the compass is set, the arrow works only while walking.

The device hangs upright on a vest and not flat like a compass on a map. `TiltCompass` uses gravity from the motion sensor to find which part of the magnetic field lies along the ground.

## Known limits

- Letters with accents lose them, and other alphabets show as question marks.
- The pictures have not been on a real screen. How readable they are in sunlight is for gate 1.
- Nobody has tried the buttons with gloves on.
