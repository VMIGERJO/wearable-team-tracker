import type { SosState, Teammate } from "../shared/teammate.ts";
import type { Place } from "./types.ts";

export interface Mate extends Teammate {
  /** The last position. Undefined before the first one. */
  place: Place | undefined;
  /** Where the teammate was before, oldest first. */
  trail: readonly { place: Place; repaired: boolean }[];
  /** Positions since the power came on: from their own message, from a later one, and lost. */
  positions: { direct: number; repaired: number; missing: number };
}

/** The pieces of a route on their way to the team. */
export interface Sharing {
  active: boolean;
  sent: number;
  count: number;
  /** Any of them, for the whole route. */
  needed: number;
}

/** The radio, and what the device heard with it. */
export interface TeamState {
  mates: readonly Mate[];
  sos: SosState;
  /** Who confirmed the call for help, if the device still knows. */
  confirmedBy: string | undefined;
  /** Since the power came on. */
  sent: number;
  /** Messages that came a second time, and were refused. */
  repeated: number;
  /** Places in `settings`: now, and after the next rounds that everyone has in common. */
  setting: number;
  nextSetting: number;
  sharing: Sharing;
}

/** Invented. The visitor is the first member, and the last one sits still. */
export const memberNames = ["You", "Anna", "Bram", "Cleo", "Daan", "Elif", "Femke", "Gust"];
/** Who calls for help when the visitor asks for it. */
export const CALLER = 3;

/** The same as kRadioSettings in team_radio.hpp. The last one is only for the pieces of a route. */
export const settings = [
  { name: "Usual", megahertz: 868.3, milliwatts: 25, factor: 9, band: 0 },
  { name: "Strong", megahertz: 869.525, milliwatts: 158, factor: 9, band: 1 },
  { name: "Far", megahertz: 869.525, milliwatts: 158, factor: 10, band: 1 },
  { name: "Route pieces", megahertz: 869.525, milliwatts: 158, factor: 7, band: 1 },
] as const;
/** What the law allows in each of the two bands: 1% and 10% of an hour. */
export const AIRTIME_ALLOWED_SECONDS = [36, 360] as const;
