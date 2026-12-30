/** The parts of the drawing that open something, in the order that the data flows. */
export const partNames = {
  gps: "GPS",
  motion: "Steps and compass",
  tracker: "Tracker",
  track: "Stored track",
  routes: "Routes app",
  team: "Teammates",
} as const;
export type Part = keyof typeof partNames;
export type View = Part | "overview";
export const order = Object.keys(partNames) as Part[];

/** The names in the drawing of what has no code yet. It is drawn dashed. */
export const planned = ["routes-app", "teammates"] as const;

export const viewOf = (hash: string): View =>
  order.find((part) => `#${part}` === hash) ?? "overview";

/** Where each part can be clicked in the wide drawing. */
export const areas: Record<Part, string> = {
  gps: "M212 8H424V122H212z",
  motion: "M214 258H434V374H214z",
  tracker: "M438 42H594V358H438z",
  track: "M640 144H790V358H640z",
  routes: "M820 164H1040V358H820z",
  team: "M1060 140H1186V358H1060z",
};

/** The same for the drawing on a phone. */
export const phoneAreas: Record<Part, string> = {
  gps: "M80 3H206V68H80z",
  motion: "M74 74H216V150H74z",
  tracker: "M252 3H352V161H252z",
  track: "M3 164H112V270H3z",
  routes: "M130 164H250V270H130z",
  team: "M268 164H387V270H268z",
};
