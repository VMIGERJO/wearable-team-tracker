import type { ComponentChildren } from "preact";

type Kind = "real" | "stand-in" | "planned";

const kindText: Record<Kind, string> = {
  real: "Project code, runs here",
  "stand-in": "Simulated",
  planned: "Not built yet",
};

/** In the order that the data flows. Change a kind when its milestone is done. */
const parts: { name: string; text: string; kind: Kind }[] = [
  { name: "Walker", text: "Follows an invented path at walking speed", kind: "stand-in" },
  {
    name: "GPS receiver",
    text: "Drifts, is worse under trees, and can jump",
    kind: "stand-in",
  },
  { name: "Motion sensor", text: "Moves up and down with each step", kind: "stand-in" },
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
  { name: "Teammates", text: "Positions and a call for help by radio", kind: "planned" },
  {
    name: "Position without GPS",
    text: "From steps and compass, with a circle that shows the doubt",
    kind: "planned",
  },
  { name: "Activity", text: "Tells walking, running and lying still apart", kind: "planned" },
  { name: "Real hardware", text: "Nothing has run on a real board yet", kind: "planned" },
];

export function Parts(): ComponentChildren {
  return (
    <section className="panel parts" aria-labelledby="parts-title">
      <h2 id="parts-title">What is built so far</h2>
      <ul>
        {parts.map(({ name, text, kind }) => (
          <li key={name} className={`part-block ${kind}`}>
            <strong>{name}</strong>
            <span>{text}</span>
            <span className="kind">{kindText[kind]}</span>
          </li>
        ))}
      </ul>
    </section>
  );
}
