/** In the order of SosState in team_message.hpp. */
export const sosStates = ["none", "calling", "confirmed", "ended"] as const;
export type SosState = (typeof sosStates)[number];

/** What a tracker knows about a teammate, from the messages that it heard. */
export interface Teammate {
  number: number;
  name: string;
  wasHeard: boolean;
  /** Whether any message had a position in it. */
  hasPlace: boolean;
  /** Seconds since the teammate was there. */
  age: number;
  /** In metres, of the circle around an estimated place. Undefined when GPS gave it. */
  radius: number | undefined;
  /** In metres. Undefined when one of the two has no position. */
  distance: number | undefined;
  /** Degrees from north. */
  direction: number;
  sos: SosState;
}

export const needsHelp = ({ sos }: { sos: SosState }): boolean =>
  sos === "calling" || sos === "confirmed";
