import { checkRestart } from "./check.ts";
import { Device, Hardware, type Modules, PowerCut } from "./hardware.ts";
import { START_OF_WALK, type TrackPart } from "./types.ts";
import { tornSlots } from "./walk.ts";

const SECTORS = 32;
const SLOT_BYTES = 64;

export interface CutProgress {
  cuts: number;
  points: number;
  halfWrites: number;
  /** The most that one cut has cost, in seconds. */
  mostLost: number;
  /** Stored parts that a cut has damaged. */
  broken: number;
  illegalWrites: number;
}

/** One device after another on the same walk and flash, each stopped at a random byte. */
export function* cutPowerAtRandom(
  modules: Modules,
  cuts: number,
  random: () => number = Math.random,
): Generator<CutProgress, undefined> {
  const hardware = new Hardware(modules, SECTORS, Math.floor(random() * 2 ** 31));
  let device = new Device(modules, hardware);
  let parts: TrackPart[] = [];
  let seconds = 0;
  let mostLost = 0;
  let broken = 0;
  for (let cut = 1; cut <= cuts; cut++) {
    const poweredOnAt = seconds;
    // Somewhere in the next 20 slots.
    hardware.cutPowerAfter(Math.floor(random() * 20 * SLOT_BYTES));
    try {
      while (true) {
        seconds++;
        hardware.advanceSecond();
        device.second();
        parts.push(...device.readNew().parts);
      }
    } catch (error) {
      if (!(error instanceof PowerCut)) throw error;
    }
    hardware.powerOn();
    device = new Device(modules, hardware);
    const { parts: found, marks } = device.readNew();
    const check = checkRestart(parts, found, {
      unix: START_OF_WALK + seconds,
      uptime: seconds - poweredOnAt,
    });
    parts = found;
    broken += check.broken;
    mostLost = Math.max(mostLost, check.lostSeconds);
    const { capacity, free } = device.memory;
    yield {
      cuts: cut,
      points: parts.reduce((sum, part) => sum + part.points.length, 0),
      halfWrites: tornSlots(parts, capacity - free, marks).length,
      mostLost,
      broken,
      illegalWrites: hardware.illegalWrites,
    };
  }
  return undefined;
}
