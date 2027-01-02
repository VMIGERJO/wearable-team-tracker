import route from "../../../simulation/routes/loop.json?raw";
import { checkRestart, type RestartCheck } from "./check.ts";
import { Computer, type CopiedWalk } from "./computer.ts";
import { Device, Hardware, type Modules, PowerCut } from "./hardware.ts";
import { CALLER, memberNames, type TeamState } from "./team.ts";
import {
  type Acceleration,
  type Activity,
  type Guidance,
  type GuideMode,
  type Place,
  type Point,
  type SavedPlace,
  type ScreenPicture,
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
/** Seconds of activity to draw. */
const ACTIVITY_SHOWN = 300;
/** The wearer holds the SOS button a bit longer than the 3 seconds that it takes. */
const HOLD_SECONDS = 4;
/** The page tells about a repeated message for this long. */
const REPEAT_SHOWN = 90;
const TICKS_PER_SECOND = 20;
/** How long the wearer holds the select button, in ticks. */
const PRESS_TICKS = 4;
const HOLD_TICKS = 16;
/** The screen of the tracker goes dark this long after a press. */
const WATCHES_SECONDS = 30;
const WRONG_TURN_DEGREES = 80;
/** Close enough to the route to walk on without help. */
const BACK_ON_ROUTE_METRES = 8;
/** After this long at the finish, the walker has begun the next round. */
const NEXT_ROUND_SECONDS = 60;

export interface GpsFix {
  place: Place;
  /** The device did not believe it. */
  refused: boolean;
}

/** What the visitor lets the walker do. */
export type Doing = Exclude<Activity, "unknown">;

export interface ActivityAt {
  real: Doing;
  /** What the device says. */
  recognised: Activity;
}

export interface Estimate {
  error: number;
  radius: number;
}

export interface Restart extends RestartCheck {
  /** The write that was cut off left half a slot behind, which the device skipped. */
  skippedHalf: boolean;
}

/**
 * What the walker does: follow the path, walk away from it, go where the device points, or stay
 * where the device led to.
 */
export type Walker = "path" | "astray" | "guided" | "arrived";

/** The cable, and the computer at its other end. */
export interface Usb {
  connected: boolean;
  copying: boolean;
  /** Bytes of the route in the flash of the device, as it last told. */
  routeBytes: number;
  walks: readonly CopiedWalk[];
  canErase: boolean;
}

/** What the page shows. A new object after every change. */
export interface Snapshot {
  /** Since the start of the walk. */
  seconds: number;
  powered: boolean;
  full: boolean;
  /** False between two walks, after one was ended over USB. */
  recording: boolean;
  usb: Usb;
  team: TeamState;
  radioBlocked: boolean;
  /** Much is lost between everyone, as with hills in between. */
  weakSignals: boolean;
  /** Teammates who have the whole route that this tracker sent. */
  matesWithRoute: number;
  /** Seconds that the radio was sending in the last hour, in each band. */
  airtimeUsed: readonly [usual: number, strong: number];
  /** A teammate asks for help. */
  mateCalls: boolean;
  /** Someone sent an old message again, a moment ago. */
  repeating: boolean;
  gpsBlocked: boolean;
  jumping: boolean;
  doing: Doing;
  walker: Walker;
  /** Where the walker really is, which only a simulation knows. */
  real: { place: Place; direction: number };
  /** Undefined without power or without a position. */
  here: Point;
  /** Of the circle around an estimated position. Undefined when GPS gives it. */
  radius: number | undefined;
  /** Metres for one step, as the device has learned it. */
  stepLength: number | undefined;
  satellites: number;
  refused: number;
  /** Steps since the power came on: counted by the device, and really taken. */
  steps: { counted: number; real: number };
  heading: number | undefined;
  activity: Activity;
  /** The last five minutes, for each second. */
  activityLog: readonly ActivityAt[];
  samples: readonly Acceleration[];
  fixes: readonly GpsFix[];
  /** Metres between the position of GPS and the real place, for each second. */
  errors: readonly (number | undefined)[];
  /** The same for the estimate, with the radius of its circle. */
  estimates: readonly (Estimate | undefined)[];
  /** Undefined without power. */
  screen: ScreenPicture | undefined;
  /** The visitor pressed a button of the tracker a moment ago, and reads its screen. */
  watching: boolean;
  mode: GuideMode;
  guidance: Guidance | undefined;
  /** The route or way back that the device follows. */
  line: readonly Place[];
  /** Read back from the simulated flash, like the parts. */
  saved: readonly SavedPlace[];
  parts: readonly TrackPart[];
  /** Slots with the start or end of a walk. */
  marks: readonly number[];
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

/** What only a device with power knows. */
const nothingKnown = {
  here: undefined,
  radius: undefined,
  stepLength: undefined,
  satellites: 0,
  heading: undefined,
  activity: "unknown",
  activityLog: [],
  samples: [],
  fixes: [],
  errors: [],
  estimates: [],
  waiting: [],
  team: {
    mates: [],
    sos: "none",
    confirmedBy: undefined,
    sent: 0,
    repeated: 0,
    setting: 0,
    nextSetting: 0,
    sharing: { active: false, sent: 0, count: 0, needed: 0 },
  },
  screen: undefined,
  watching: false,
  mode: "none",
  guidance: undefined,
  line: [],
} satisfies Partial<Snapshot>;

const metresBetween = (a: Place, b: Place): number =>
  Math.hypot(a.east - b.east, a.north - b.north);

/** The walker, the simulated hardware, and the device while it has power. */
export class Walk {
  readonly #modules: Modules;
  readonly #random: () => number;
  readonly #hardware: Hardware;
  readonly world: World;
  readonly #computer = new Computer();
  #routeBytes = 0;
  #device: Device | undefined;
  #poweredOnAt = 0;
  #stepsAtPowerOn = 0;
  #jumpUntil = 0;
  #releaseAt = 0;
  /** Ticks that the select button stays down. */
  #heldFor = 0;
  #pressedAt = -Infinity;
  #repeatedAt = -Infinity;
  #finishedAt: number | undefined;
  #cutAt: { unix: number; uptime: number } | undefined;
  #state: Snapshot;

  constructor(modules: Modules, random: () => number = Math.random) {
    this.#modules = modules;
    this.#random = random;
    this.#hardware = new Hardware(modules, SECTORS, this.#pick(2 ** 31));
    this.world = { path: this.#hardware.path, woods: this.#hardware.woods };
    const device = this.#start();
    this.#computer.plugIn((bytes) => device.overUsb(bytes));
    this.#computer.sendRoute(route);
    this.#routeBytes = this.#computer.routeBytes;
    const key = Uint8Array.from({ length: 32 }, () => this.#pick(256));
    const setup = this.#computer.setUpTeam(1, key, memberNames);
    this.#hardware.createTeam(setup, this.#pick(2 ** 31));
    this.#computer.pull();
    const { capacity, free } = device.memory;
    this.#state = {
      ...nothingKnown,
      recording: true,
      usb: this.#usb(),
      seconds: 0,
      powered: true,
      full: false,
      radioBlocked: false,
      weakSignals: false,
      matesWithRoute: 0,
      airtimeUsed: [0, 0],
      mateCalls: false,
      repeating: false,
      gpsBlocked: false,
      jumping: false,
      doing: "walking",
      walker: "path",
      real: this.#real(),
      refused: 0,
      steps: { counted: 0, real: 0 },
      ...this.#followed(device),
      saved: [],
      parts: [],
      marks: [],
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

  #start(): Device {
    const device = new Device(this.#modules, this.#hardware);
    this.#device = device;
    return device;
  }

  #real(): Snapshot["real"] {
    return { place: this.#hardware.truePlace, direction: this.#hardware.trueDirection };
  }

  /** One second passes. The walker goes on, also when the device has no power. */
  second(): void {
    this.#hardware.advanceSecond();
    const seconds = this.#state.seconds + 1;
    if (seconds > this.#releaseAt) this.#hardware.pressSos(false);
    for (let i = 0; i < TICKS_PER_SECOND; i++) {
      this.#hardware.tick();
      this.#hardware.pressSelect(this.#heldFor-- > 0);
      this.#untilPowerCut((device) => device.poll());
    }
    const jumping = seconds < this.#jumpUntil && !this.#state.gpsBlocked;
    this.#state = {
      ...this.#state,
      seconds,
      jumping,
      real: this.#real(),
      airtimeUsed: this.#hardware.airtimeUsed,
      matesWithRoute: this.#hardware.matesWithRoute,
      repeating: seconds - this.#repeatedAt < REPEAT_SHOWN,
      watching: seconds - this.#pressedAt < WATCHES_SECONDS && this.#device !== undefined,
    };
    if (this.#device && !this.#state.full) this.#useDevice(this.#device);
    if (this.#device) this.#followButtons(this.#device);
    if (this.#computer.isConnected) {
      this.#computer.second();
      this.#state = { ...this.#state, usb: this.#usb() };
    }
    this.#lead();
  }

  #usb(): Usb {
    return {
      connected: this.#computer.isConnected,
      copying: this.#computer.isCopying,
      routeBytes: this.#routeBytes,
      walks: this.#computer.walks,
      canErase: this.#computer.canErase,
    };
  }
  /** What the computer did may have changed the log. */
  #afterUsb(device: Device): void {
    this.#state = {
      ...this.#state,
      ...this.#stored(device),
      full: device.memory.free === 0,
      recording: device.isRecording,
      usb: this.#usb(),
    };
  }

  plugIn(): void {
    const device = this.#device;
    if (!device) return;
    this.#computer.plugIn((bytes) => device.overUsb(bytes));
    this.#routeBytes = this.#computer.routeBytes;
    this.#afterUsb(device);
  }
  /** In the middle of a copy that is fine. */
  pullCable(): void {
    this.#computer.pull();
    this.#state = { ...this.#state, usb: this.#usb() };
  }
  copyWalks(): void {
    if (!this.#device || !this.#computer.isConnected) return;
    this.#computer.beginCopy();
    this.#afterUsb(this.#device);
  }
  eraseWalks(): void {
    if (!this.#device || !this.#computer.canErase) return;
    this.#computer.erase();
    this.#state = { ...this.#state, parts: [], saved: [], marks: [], torn: [] };
    this.#afterUsb(this.#device);
  }

  /** Returns whether the device still has power. */
  #untilPowerCut(use: (device: Device) => void): boolean {
    if (!this.#device) return false;
    try {
      use(this.#device);
      return true;
    } catch (error) {
      if (!(error instanceof PowerCut)) throw error;
      this.#powerOff();
      return false;
    }
  }
  #useDevice(device: Device): void {
    if (this.#untilPowerCut(() => device.second())) this.#show(device);
  }

  #show(device: Device): void {
    const { lastFix: fix } = this.#hardware;
    const { here, radius, memory } = device;
    const { place } = this.#state.real;
    const error = here && metresBetween(here, place);
    const isEstimate = error !== undefined && radius !== undefined;
    this.#state = {
      ...this.#state,
      here,
      radius,
      stepLength: device.stepLength,
      satellites: device.satellites,
      refused: device.refused,
      steps: {
        counted: device.steps,
        real: this.#hardware.trueSteps - this.#stepsAtPowerOn,
      },
      heading: device.heading,
      activity: device.activity,
      activityLog: [
        ...this.#state.activityLog,
        { real: this.#really(), recognised: device.activity },
      ].slice(-ACTIVITY_SHOWN),
      samples: [...this.#hardware.samples],
      fixes: fix
        ? [...this.#state.fixes, { place: fix, refused: !here || radius !== undefined }].slice(
            -FIXES_SHOWN,
          )
        : this.#state.fixes.slice(1),
      errors: [...this.#state.errors, isEstimate ? undefined : error].slice(-ERRORS_SHOWN),
      estimates: [...this.#state.estimates, isEstimate ? { error, radius } : undefined].slice(
        -ERRORS_SHOWN,
      ),
      guidance: device.guidance,
      screen: device.screen,
      team: device.team,
      ...this.#stored(device),
      full: memory.free === 0,
      recording: device.isRecording,
    };
  }

  /** Adds what the device stored since the last time. */
  #stored(device: Device): Pick<Snapshot, "parts" | "saved" | "marks" | "waiting" | "used"> {
    const { parts, saved, marks } = device.readNew();
    const { capacity, free } = device.memory;
    return {
      parts: parts.length > 0 ? [...this.#state.parts, ...parts] : this.#state.parts,
      saved: saved.length > 0 ? [...this.#state.saved, ...saved] : this.#state.saved,
      marks: marks.length > 0 ? [...this.#state.marks, ...marks] : this.#state.marks,
      waiting: device.waiting,
      used: capacity - free,
    };
  }

  #followed(device: Device): Pick<Snapshot, "mode" | "line" | "guidance"> {
    return { mode: device.guideMode, line: device.line, guidance: device.guidance };
  }

  /** A press of the select button can begin or end the guiding. The walker then does as it says. */
  #followButtons(device: Device): void {
    this.#state = { ...this.#state, screen: device.screen };
    if (device.guideMode === this.#state.mode) return;
    this.#state = { ...this.#state, ...this.#followed(device) };
    if (this.#state.mode === "none") {
      this.#hardware.backToPath();
      this.#walkerIs("path");
    } else {
      this.#walkerIs("guided");
    }
  }

  /** The walker reacts to what the device shows. */
  #lead(): void {
    const { guidance, walker } = this.#state;
    if (walker === "path") this.#nextRound();
    // Someone who took a wrong turn notices nothing before the warning.
    if (walker === "astray" && (!guidance || guidance.isOff)) this.#walkerIs("guided");
    if (this.#state.walker === "guided") this.#obey(guidance);
    this.#hardware.setStanding(this.#state.doing === "upright" || this.#waits);
  }

  /** Nothing to follow, or already there. */
  get #waits(): boolean {
    const { walker, guidance } = this.#state;
    return walker === "arrived" || (walker === "guided" && !guidance);
  }
  #really(): Doing {
    const { doing } = this.#state;
    return this.#waits && doing !== "lying" ? "upright" : doing;
  }

  #obey(guidance: Guidance | undefined): void {
    if (!guidance) return;
    if (this.#state.mode !== "route") {
      if (guidance.isFinished) this.#walkerIs("arrived");
      else this.#hardware.steer(this.#state.real.direction + guidance.arrow);
      return;
    }
    if (this.#hardware.onPath) {
      this.#walkerIs("path");
    } else if (guidance.off < BACK_ON_ROUTE_METRES) {
      this.#hardware.backToPath();
      this.#walkerIs("path");
    } else {
      this.#hardware.steer(this.#state.real.direction + guidance.arrow);
    }
  }

  #walkerIs(walker: Walker): void {
    this.#state = { ...this.#state, walker };
  }

  /** The path goes round, so after the finish the walker begins again. */
  #nextRound(): void {
    const { guidance, seconds } = this.#state;
    if (!guidance?.isFinished) {
      this.#finishedAt = undefined;
      return;
    }
    this.#finishedAt ??= seconds;
    if (seconds - this.#finishedAt >= NEXT_ROUND_SECONDS) this.#device?.followRoute();
  }

  #powerOff(): void {
    this.#hardware.pressSos(false);
    this.#heldFor = 0;
    this.#device = undefined;
    this.#computer.pull();
    this.#cutAt = {
      unix: START_OF_WALK + this.#state.seconds,
      uptime: this.#state.seconds - this.#poweredOnAt,
    };
    this.#state = { ...this.#state, ...nothingKnown, powered: false, usb: this.#usb() };
  }

  /** The worst moment: halfway through the next write, when ten seconds are not stored yet. */
  cutPower(): void {
    if (!this.#device || this.#state.full) return;
    // With the cable in, no new walk starts after one that was copied, and nothing is written.
    this.pullCable();
    this.#hardware.cutPowerAfter(1 + this.#pick(SLOT_BYTES - 1));
    while (this.#device) this.second();
  }

  switchOn(): void {
    if (this.#device || !this.#cutAt) return;
    this.#hardware.powerOn();
    this.#poweredOnAt = this.#state.seconds;
    this.#stepsAtPowerOn = this.#hardware.trueSteps;
    const device = this.#start();
    const before = this.#state;
    const { parts, saved, marks } = device.readNew();
    const { capacity, free } = device.memory;
    const torn = tornSlots(parts, capacity - free, [
      ...marks,
      ...saved.map(({ slot }) => slot),
    ]);
    const check = checkRestart(before.parts, parts, this.#cutAt);
    this.#state = {
      ...before,
      powered: true,
      // The device only knows its route now, so that is where it leads.
      walker: before.walker === "arrived" ? "guided" : before.walker,
      ...this.#followed(device),
      parts,
      saved,
      marks,
      recording: true,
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

  setRadioBlocked(radioBlocked: boolean): void {
    this.#hardware.blockRadio(radioBlocked);
    this.#state = { ...this.#state, radioBlocked };
  }
  setWeakSignals(weakSignals: boolean): void {
    this.#hardware.weakenSignals(weakSignals);
    this.#state = { ...this.#state, weakSignals };
  }
  /** Sends the stored route to everyone by radio. Takes ten seconds for each piece. */
  shareRoute(): void {
    const device = this.#device;
    if (!device || !device.shareRoute()) return;
    this.#hardware.forgetRoutes();
    this.#state = { ...this.#state, team: device.team, matesWithRoute: 0 };
  }
  /** Calls for help, or ends the call. */
  holdSos(): void {
    if (!this.#device) return;
    this.#hardware.pressSos(true);
    this.#releaseAt = this.#state.seconds + HOLD_SECONDS;
  }
  /** The select button: a press goes to the next page, and a hold does what the page offers. */
  pressSelect(hold: boolean): void {
    if (!this.#device) return;
    this.#heldFor = hold ? HOLD_TICKS : PRESS_TICKS;
    this.#pressedAt = this.#state.seconds;
    // The button is up again in the same second.
    this.second();
  }
  setMateCalls(mateCalls: boolean): void {
    this.#hardware.setCalling(CALLER, mateCalls);
    this.#state = { ...this.#state, mateCalls };
  }
  /** Someone recorded a message of a teammate, and sends it again. */
  repeatMessage(): void {
    if (this.#hardware.repeatMessage()) this.#repeatedAt = this.#state.seconds;
  }

  setDoing(doing: Doing): void {
    this.#hardware.setRunning(doing === "running");
    this.#hardware.setLying(doing === "lying");
    this.#hardware.setStanding(doing === "upright" || this.#waits);
    this.#state = { ...this.#state, doing };
  }

  /** For some seconds, GPS says that the walker is more than 200 m away. */
  jumpGps(): void {
    this.#hardware.jumpGps(JUMP_SECONDS);
    this.#jumpUntil = this.#state.seconds + JUMP_SECONDS + 1;
    this.#state = { ...this.#state, jumping: !this.#state.gpsBlocked };
  }

  /** Whether the device can warn about a wrong turn now. */
  get canGoWrong(): boolean {
    const { guidance, mode, walker } = this.#state;
    return guidance !== undefined && mode !== "straight" && walker !== "arrived";
  }

  /** The walker leaves the path, to the side where the map has the most room. */
  takeWrongTurn(): void {
    if (!this.canGoWrong || this.#state.walker === "astray") return;
    const { place, direction } = this.#state.real;
    const middle = { east: 500, north: 310 };
    const [left, right] = [-1, 1].map((side) => {
      const degrees = direction + side * WRONG_TURN_DEGREES;
      const radians = (degrees * Math.PI) / 180;
      const there = {
        east: place.east + 100 * Math.sin(radians),
        north: place.north + 100 * Math.cos(radians),
      };
      return { degrees, away: metresBetween(there, middle) };
    });
    if (!left || !right) return;
    this.#hardware.steer((left.away < right.away ? left : right).degrees);
    this.#walkerIs("astray");
  }

  /** The device leads to the start (0) or a saved point, and the walker follows its arrow. */
  goBack(target: number, straight: boolean): void {
    if (!this.#device?.goBack(target, straight)) return;
    this.#state = { ...this.#state, ...this.#followed(this.#device), walker: "guided" };
  }

  followRoute(): void {
    if (!this.#device) return;
    this.#device.followRoute();
    this.#state = { ...this.#state, ...this.#followed(this.#device), walker: "guided" };
  }

  savePlace(): void {
    const device = this.#device;
    if (!device || this.#state.full || !device.savePoint()) return;
    this.#state = { ...this.#state, ...this.#stored(device) };
  }
}

/** Each slot holds a part, or something else that is known, or half a write. */
export function tornSlots(
  parts: readonly TrackPart[],
  used: number,
  others: readonly number[],
): number[] {
  const whole = new Set([...parts.map(({ slot }) => slot), ...others]);
  return Array.from({ length: used }, (_, slot) => slot).filter((slot) => !whole.has(slot));
}
