import type { SosState, Teammate } from "../shared/teammate.ts";
import type { Place } from "./types.ts";

export interface Mate extends Teammate {
  /** The last position. Undefined before the first one. */
  place: Place | undefined;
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
  /** How many messages fit in the airtime that is saved up. */
  saved: number;
}

/** Invented. The visitor is the first member, and the last one sits still. */
export const memberNames = ["You", "Anna", "Bram", "Cleo", "Daan", "Elif", "Femke", "Gust"];
/** Who calls for help when the visitor asks for it. */
export const CALLER = 3;
/** The law allows a radio in this band 1% of an hour. */
export const AIRTIME_ALLOWED_SECONDS = 36;
