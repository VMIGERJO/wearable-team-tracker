/** Metres on the invented map. North is up. */
export interface Place {
  east: number;
  north: number;
}

export interface Wood {
  middle: Place;
  radius: number;
}

/** Undefined when the device had no position that it believed. */
export type Point = Place | undefined;

/** Ten seconds of a walk or less, as read back from the flash. */
export interface TrackPart {
  slot: number;
  /** Seconds since 1970, or since power-on when the clock was not set. */
  time: number;
  clockWasSet: boolean;
  points: Point[];
  steps: number;
  /** Hundredths of a degree from magnetic north. */
  heading: number | undefined;
  /** Metres around the points, when they are estimates. Undefined when they come from GPS. */
  radius: number | undefined;
}

/** A place that the device stored to go back to. */
export interface SavedPlace {
  slot: number;
  place: Place;
}

/** In the order of GuideMode in guide.hpp. */
export const guideModes = ["none", "route", "back", "straight"] as const;
export type GuideMode = (typeof guideModes)[number];

/** What the device would show on its screen. Distances are in metres. */
export interface Guidance {
  /** A code of the routes app. */
  next: number;
  toNext: number;
  toEnd: number;
  /** To the closest part of the route. */
  off: number;
  isOff: boolean;
  isFinished: boolean;
  /** Degrees to turn from where the walker faces, right is positive. */
  arrow: number;
}

/** What the device code drew. Black without power, and after a while without a press. */
export interface ScreenPicture {
  isOn: boolean;
  /** Eight dots in a byte, the left one in the lowest bit, row by row from the top. */
  dots: Uint8Array;
}
export const SCREEN_WIDTH = 128;
export const SCREEN_HEIGHT = 64;

/** In the order of Activity in activity.hpp. */
export const activities = ["unknown", "lying", "upright", "walking", "running"] as const;
export type Activity = (typeof activities)[number];

/** In thousandths of g. */
export type Acceleration = [x: number, y: number, z: number];

export const SECONDS_PER_POINT = 2;
export const SAMPLES_PER_SECOND = 50;
/** The first moment of the walk, the same as in simulated_walk.hpp: 4 January 2027, 09:00 UTC. */
export const START_OF_WALK = 1_799_053_200;
