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
}

/** In thousandths of g. */
export type Acceleration = [x: number, y: number, z: number];

export const SECONDS_PER_POINT = 2;
export const SAMPLES_PER_SECOND = 50;
/** The first moment of the walk, the same as in simulated_walk.hpp: 4 January 2027, 09:00 UTC. */
export const START_OF_WALK = 1_799_053_200;
