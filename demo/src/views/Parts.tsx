import { type DemoPart, PartList } from "@vmigerjo/ui-kit/demo";
import type { ComponentChildren } from "preact";

/** In the order that the data flows. Change a kind when its milestone is done. */
const parts: DemoPart[] = [
  {
    name: "Walker",
    text: "Follows an invented path, and can run, stand or lie down",
    kind: "stand-in",
  },
  {
    name: "GPS receiver",
    text: "Drifts, is worse under trees, and can jump",
    kind: "stand-in",
  },
  {
    name: "Motion sensor",
    text: "Feels gravity and the bounce of each step",
    kind: "stand-in",
  },
  { name: "Compass", text: "Pulled aside by metal and magnetic north", kind: "stand-in" },
  { name: "Jump check", text: "Refuses positions that nobody can reach on foot", kind: "real" },
  { name: "Step counter", text: "Finds the steps in the acceleration", kind: "real" },
  { name: "Track recorder", text: "Stores a point every two seconds", kind: "real" },
  { name: "Log", text: "Keeps what is stored safe when the power fails", kind: "real" },
  {
    name: "Route",
    text: "Gives the next turn, and warns when the walker leaves the route",
    kind: "real",
  },
  {
    name: "Way back",
    text: "Turns the stored track around and leaves out its loops",
    kind: "real",
  },
  { name: "Memory chip", text: "Follows the rules of real flash memory", kind: "stand-in" },
  {
    name: "USB exchange",
    text: "Takes a route, and gives back the recorded walks",
    kind: "real",
  },
  {
    name: "Routes app",
    text: "This page plays its part, with a route file that the app made",
    kind: "stand-in",
  },
  {
    name: "Team positions",
    text: "Takes turns on the radio, encrypts, and keeps to the limit on radio time",
    kind: "real",
  },
  {
    name: "Call for help",
    text: "Repeats until the tracker of a teammate confirms",
    kind: "real",
  },
  {
    name: "Teammates",
    text: "Seven invented walkers, whose trackers run the same code",
    kind: "stand-in",
  },
  {
    name: "Radio settings",
    text: "The team changes together when messages get lost",
    kind: "real",
  },
  {
    name: "Repair data",
    text: "Each message also has the two positions before it",
    kind: "real",
  },
  {
    name: "Route by radio",
    text: "In pieces, with spare ones for what gets lost",
    kind: "real",
  },
  { name: "Radio", text: "Reaches 3 km, and loses messages that collide", kind: "stand-in" },
  {
    name: "Position without GPS",
    text: "From steps and compass, with a circle that the walker should be in",
    kind: "real",
  },
  {
    name: "Activity",
    text: "A small AI model tells walking, running and lying still apart",
    kind: "real",
  },
  {
    name: "Screen",
    text: "Every dot is drawn by the code for the T-Beam Supreme",
    kind: "real",
  },
  {
    name: "Real hardware",
    text: "The programs for two boards are built, and have not run on one yet",
    kind: "planned",
  },
];

export function Parts(): ComponentChildren {
  return <PartList parts={parts} />;
}
