import { checkRestart, type RestartCheck } from "./check.ts";
import { Device, Hardware, type Modules, PowerCut } from "./hardware.ts";
import {
  type Acceleration,
  type Place,
  type Point,
  START_OF_WALK,
  type TrackPart,
  type Wood,
} from "./types.ts";

/** 16 sectors hold 1,024 slots, almost three hours. Twelve hours need 68 sectors. */
const SECTORS = 16;
const SLOT_BYTES = 64;
const JUMP_SECONDS = 12;
/** The page draws the last minute of GPS. */
const FIXES_SHOWN = 60;
/** Seconds of GPS error to draw. */
const ERRORS_SHOWN = 600;

export interface GpsFix {
  place: Place;
  /** The device did not believe it. */
  refused: boolean;
}

export interface Restart extends RestartCheck {
  /** The write that was cut off left half a slot behind, which the device skipped. */
  skippedHalf: boolean;
}

/** What the page shows. A new object after every change. */
export interface Snapshot {
  /** Since the start of the walk. */
  seconds: number;
  powered: boolean;
  full: boolean;
  gpsBlocked: boolean;
  jumping: boolean;
  standing: boolean;
  /** Where the walker really is, which only a simulation knows. */
  real: { place: Place; direction: number };
  /** Undefined without power or without a position. */
  here: Point;
  satellites: number;
  refused: number;
  /** Steps since the power came on: counted by the device, and really taken. */
  steps: { counted: number; real: number };
  heading: number | undefined;
  samples: readonly Acceleration[];
  fixes: readonly GpsFix[];
  /** Metres between the position of the device and the real place, for each second. */
  errors: readonly (number | undefined)[];
  /** Read back from the simulated flash. */
  parts: readonly TrackPart[];
  waiting: readonly Point[];
  /** Slots with half a write. */
  torn: readonly number[];
  capacity: number;
  used: number;
  /** The last power cut, checked after the restart. */
  lastRestart: Restart | undefined;
  /** Stored parts that a cut has damaged. Must stay 0. */
  brokenEver: number;
}

/** The invented map, which stays the same. */
export interface World {
  path: Place[];
  woods: Wood[];
}

const metresBetween = (a: Place, b: Place): number =>
  Math.hypot(a.east - b.east, a.north - b.north);

/** The walker, the simulated hardware, and the device while it has power. */
export class Walk {
  readonly #modules: Modules;
  readonly #random: () => number;
  readonly #hardware: Hardware;
  readonly world: World;
  #device: Device | undefined;
  #poweredOnAt = 0;
  #stepsAtPowerOn = 0;
  #jumpUntil = 0;
  #cutAt: { unix: number; uptime: number } | undefined;
  #state: Snapshot;

  constructor(modules: Modules, random: () => number = Math.random) {
    this.#modules = modules;
    this.#random = random;
    this.#hardware = new Hardware(modules, SECTORS, this.#pick(2 ** 31));
    this.world = { path: this.#hardware.path, woods: this.#hardware.woods };
    const device = new Device(modules, this.#hardware);
    this.#device = device;
    const { capacity, free } = device.memory;
    this.#state = {
      seconds: 0,
      powered: true,
      full: false,
      gpsBlocked: false,
      jumping: false,
      standing: false,
      real: this.#real(),
      here: undefined,
      satellites: 0,
      refused: 0,
      steps: { counted: 0, real: 0 },
      heading: undefined,
      samples: [],
      fixes: [],
      errors: [],
      parts: [],
      waiting: [],
      torn: [],
      capacity,
      used: capacity - free,
      lastRestart: undefined,
      brokenEver: 0,
    };
  }

  get snapshot(): Snapshot {
    return this.#state;
  }

  #pick(below: number): number {
    return Math.floor(this.#random() * below);
  }

  #real(): Snapshot["real"] {
    return { place: this.#hardware.truePlace, direction: this.#hardware.trueDirection };
  }

  /** One second passes. The walker goes on, also when the device has no power. */
  second(): void {
    this.#hardware.advanceSecond();
    const seconds = this.#state.seconds + 1;
    const jumping = seconds < this.#jumpUntil && !this.#state.gpsBlocked;
    this.#state = { ...this.#state, seconds, jumping, real: this.#real() };
    if (!this.#device || this.#state.full) return;
    try {
      this.#device.second();
    } catch (error) {
      if (!(error instanceof PowerCut)) throw error;
      this.#powerOff();
      return;
    }
    this.#show(this.#device);
  }

  #show(device: Device): void {
    const { lastFix: fix } = this.#hardware;
    const { here, memory } = device;
    const { place } = this.#state.real;
    const news = device.readNew();
    this.#state = {
      ...this.#state,
      here,
      satellites: device.satellites,
      refused: device.refused,
      steps: {
        counted: device.steps,
        real: this.#hardware.trueSteps - this.#stepsAtPowerOn,
      },
      heading: device.heading,
      samples: [...this.#hardware.samples],
      fixes: fix
        ? [...this.#state.fixes, { place: fix, refused: !here }].slice(-FIXES_SHOWN)
        : this.#state.fixes.slice(1),
      errors: [...this.#state.errors, here && metresBetween(here, place)].slice(-ERRORS_SHOWN),
      parts: news.length > 0 ? [...this.#state.parts, ...news] : this.#state.parts,
      waiting: device.waiting,
      full: memory.free === 0,
      used: memory.capacity - memory.free,
    };
  }

  #powerOff(): void {
    this.#device = undefined;
    this.#cutAt = {
      unix: START_OF_WALK + this.#state.seconds,
      uptime: this.#state.seconds - this.#poweredOnAt,
    };
    this.#state = {
      ...this.#state,
      powered: false,
      here: undefined,
      satellites: 0,
      heading: undefined,
      samples: [],
      fixes: [],
      errors: [],
      waiting: [],
    };
  }

  /** The worst moment: halfway through the next write, when ten seconds are not stored yet. */
  cutPower(): void {
    if (!this.#device || this.#state.full) return;
    this.#hardware.cutPowerAfter(1 + this.#pick(SLOT_BYTES - 1));
    while (this.#device) this.second();
  }

  switchOn(): void {
    if (this.#device || !this.#cutAt) return;
    this.#hardware.powerOn();
    this.#poweredOnAt = this.#state.seconds;
    this.#stepsAtPowerOn = this.#hardware.trueSteps;
    const device = new Device(this.#modules, this.#hardware);
    this.#device = device;
    const before = this.#state;
    const parts = device.readNew();
    const { capacity, free } = device.memory;
    const torn = tornSlots(parts, capacity - free);
    const check = checkRestart(before.parts, parts, this.#cutAt);
    this.#state = {
      ...before,
      powered: true,
      parts,
      torn,
      used: capacity - free,
      refused: 0,
      steps: { counted: 0, real: 0 },
      lastRestart: { ...check, skippedHalf: torn.length > before.torn.length },
      brokenEver: before.brokenEver + check.broken,
    };
  }

  setGpsBlocked(gpsBlocked: boolean): void {
    this.#hardware.blockGps(gpsBlocked);
    this.#state = { ...this.#state, gpsBlocked };
  }

  setStanding(standing: boolean): void {
    this.#hardware.setStanding(standing);
    this.#state = { ...this.#state, standing };
  }

  /** For some seconds, GPS says that the walker is more than 200 m away. */
  jumpGps(): void {
    this.#hardware.jumpGps(JUMP_SECONDS);
    this.#jumpUntil = this.#state.seconds + JUMP_SECONDS + 1;
    this.#state = { ...this.#state, jumping: !this.#state.gpsBlocked };
  }
}

/** The first slot is the start of the walk, and each other slot holds a part or half a write. */
export function tornSlots(parts: readonly TrackPart[], used: number): number[] {
  const whole = new Set(parts.map((part) => part.slot));
  return Array.from({ length: used }, (_, slot) => slot).filter(
    (slot) => slot > 0 && !whole.has(slot),
  );
}
