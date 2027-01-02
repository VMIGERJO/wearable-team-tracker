import { cryptoFor } from "./crypto.ts";
import { sosStates } from "../shared/teammate.ts";
import type { Mate, TeamState } from "./team.ts";
import {
  type Acceleration,
  activities,
  type Activity,
  type Guidance,
  type GuideMode,
  guideModes,
  type Place,
  type Point,
  type SavedPlace,
  SAMPLES_PER_SECOND,
  SCREEN_HEIGHT,
  SCREEN_WIDTH,
  type ScreenPicture,
  type TrackPart,
  type Wood,
} from "./types.ts";

/** Thrown through the device code when the power fails. The device instance is then finished. */
export class PowerCut extends Error {}

const POWER_CUT = 2;
/** Starts the C++ global objects. The compiler picks this name. */
const INITIALIZE = "_initialize";
const SAMPLE_BYTES = 6;
/** Flash behind the track: 2 sectors for the walk number and 18 for the route. */
const KEPT_SECTORS = 20;
/** The page shows this much of the motion sensor. */
const SAMPLES_SHOWN = 4 * SAMPLES_PER_SECOND;

interface HardwareExports {
  memory: WebAssembly.Memory;
  [INITIALIZE]?: () => void;
  create: (sectors: number, seed: number) => void;
  transfer_address: () => number;
  flash_size: () => number;
  create_team: (size: number, seed: number) => number;
  tick: () => void;
  radio_send: (size: number) => void;
  radio_receive: () => number;
  block_radio: (blocked: number) => void;
  repeat_message: () => number;
  airtime_used: (band: number) => number;
  radio_use: (frequency: number, power: number, factor: number) => void;
  weaken_signals: (weak: number) => void;
  mates_with_route: () => number;
  forget_routes: () => void;
  press_sos: (down: number) => void;
  sos_down: () => number;
  press_select: (down: number) => void;
  select_down: () => number;
  call_of: (number: number, calling: number) => void;
  micros: () => number;
  pulse_second: () => number;
  pulse_at: () => number;
  team_flash_read: (offset: number, size: number) => number;
  team_flash_write: (offset: number, size: number) => number;
  team_flash_erase: (offset: number) => number;
  flash_read: (offset: number, size: number) => number;
  flash_write: (offset: number, size: number) => number;
  flash_erase: (offset: number) => number;
  illegal_writes: () => number;
  cut_power_after: (steps: number) => void;
  power_on: () => void;
  advance_second: () => void;
  set_standing: (standing: number) => void;
  set_lying: (lying: number) => void;
  set_running: (running: number) => void;
  steer: (degrees: number) => void;
  back_to_path: () => void;
  on_path: () => number;
  block_gps: (blocked: number) => void;
  jump_gps: (seconds: number) => void;
  gps_read: () => number;
  gps_latitude: () => number;
  gps_longitude: () => number;
  motion_read: (max: number) => number;
  compass_read: () => number;
  uptime: () => number;
  unix_time: () => number;
  true_east: () => number;
  true_north: () => number;
  true_direction: () => number;
  true_steps: () => number;
  path_length: () => number;
  path_east: (distance: number) => number;
  path_north: (distance: number) => number;
  wood_count: () => number;
  wood_east: (wood: number) => number;
  wood_north: (wood: number) => number;
  wood_radius: (wood: number) => number;
  east_of: (latitude: number, longitude: number) => number;
  north_of: (latitude: number, longitude: number) => number;
}

interface DeviceExports {
  memory: WebAssembly.Memory;
  [INITIALIZE]?: () => void;
  boot: () => number;
  second: () => number;
  read_new: () => number;
  show_waiting: () => void;
  save_point: () => number;
  is_recording: () => number;
  usb_address: () => number;
  usb_room: () => number;
  usb_receive: (size: number) => void;
  follow_route: () => number;
  go_back: (target: number, straight: number) => number;
  guide_mode: () => number;
  guide_read: () => number;
  guide_next: () => number;
  guide_to_next: () => number;
  guide_to_end: () => number;
  guide_off: () => number;
  guide_is_off: () => number;
  guide_is_finished: () => number;
  guide_arrow: () => number;
  line_count: () => number;
  line_latitude: () => number;
  line_longitude: () => number;
  line_east: (point: number) => number;
  line_north: (point: number) => number;
  team_poll: () => void;
  screen_address: () => number;
  screen_is_on: () => number;
  team_count: () => number;
  team_sos: () => number;
  team_confirmed_by: () => number;
  team_sent: () => number;
  team_setting: () => number;
  team_next_setting: () => number;
  share_route: () => number;
  is_sharing: () => number;
  shared_pieces: () => number;
  pieces_to_share: () => number;
  pieces_needed: () => number;
  team_repeated: () => number;
  team_read: (number: number) => number;
  row_name: () => number;
  row_latitude: () => number;
  row_longitude: () => number;
  row_age: () => number;
  row_radius: () => number;
  row_distance: () => number;
  row_direction: () => number;
  row_sos: () => number;
  row_direct: () => number;
  row_repaired: () => number;
  row_missing: () => number;
  trail_read: (number: number) => number;
  trail_latitude: (point: number) => number;
  trail_longitude: (point: number) => number;
  trail_repaired: (point: number) => number;
  has_position: () => number;
  latitude: () => number;
  longitude: () => number;
  satellites: () => number;
  steps: () => number;
  activity: () => number;
  heading: () => number;
  radius: () => number;
  step_length: () => number;
  refused: () => number;
  damaged_count: () => number;
  capacity: () => number;
  free_slots: () => number;
}

export interface Modules {
  device: WebAssembly.Module;
  hardware: WebAssembly.Module;
}

/** The C++ library may ask for operating system calls, such as writing an error. None are needed. */
function systemCalls(module: WebAssembly.Module): WebAssembly.Imports {
  const calls: Record<string, WebAssembly.ModuleImports> = {};
  for (const { module: from, name, kind } of WebAssembly.Module.imports(module)) {
    if (from === "board" || from === "crypto" || kind !== "function") continue;
    (calls[from] ??= {})[name] = () => {
      throw new Error(`The simulation stopped in ${name}`);
    };
  }
  return calls;
}

/** The simulated walker, sensors and flash. They outlive the device, as real parts do. */
export class Hardware {
  readonly #exports: HardwareExports;
  /** What the device took from the motion sensor, oldest first. */
  readonly samples: Acceleration[] = [];
  /** What the GPS receiver last gave the device. */
  lastFix: Point;

  constructor(modules: Modules, sectors: number, seed: number) {
    const instance = new WebAssembly.Instance(modules.hardware, {
      ...systemCalls(modules.hardware),
      crypto: cryptoFor(() => this.#exports.memory),
    });
    this.#exports = instance.exports as unknown as HardwareExports;
    this.#exports[INITIALIZE]?.();
    this.#exports.create(sectors + KEPT_SECTORS, seed);
  }

  /** Cuts the power after this many more bytes have been written. */
  cutPowerAfter(bytes: number): void {
    this.#exports.cut_power_after(bytes);
  }
  powerOn(): void {
    this.#exports.power_on();
    this.samples.length = 0;
  }
  advanceSecond(): void {
    this.#exports.advance_second();
    this.lastFix = undefined;
  }
  /** A twentieth of a second for the radio and the teammates. */
  tick(): void {
    this.#exports.tick();
  }
  /** The teammates get the same message as the device of the visitor. */
  createTeam(setup: Uint8Array, seed: number): void {
    const { memory, transfer_address: address, create_team: create } = this.#exports;
    new Uint8Array(memory.buffer, address(), setup.length).set(setup);
    if (!create(setup.length, seed)) throw new Error("A teammate did not accept the setup");
  }
  blockRadio(blocked: boolean): void {
    this.#exports.block_radio(Number(blocked));
  }
  /** Someone sends an old message of a teammate again. Returns false if there is none yet. */
  repeatMessage(): boolean {
    return this.#exports.repeat_message() !== 0;
  }
  /** Seconds that the radio of the visitor was sending in the last hour, in each band. */
  get airtimeUsed(): [usual: number, strong: number] {
    return [this.#exports.airtime_used(0), this.#exports.airtime_used(1)];
  }
  weakenSignals(weak: boolean): void {
    this.#exports.weaken_signals(Number(weak));
  }
  /** How many teammates have the whole route that came by radio. */
  get matesWithRoute(): number {
    return this.#exports.mates_with_route();
  }
  forgetRoutes(): void {
    this.#exports.forget_routes();
  }
  pressSos(down: boolean): void {
    this.#exports.press_sos(Number(down));
  }
  pressSelect(down: boolean): void {
    this.#exports.press_select(Number(down));
  }
  setCalling(teammate: number, calling: boolean): void {
    this.#exports.call_of(teammate, Number(calling));
  }
  setStanding(standing: boolean): void {
    this.#exports.set_standing(Number(standing));
  }
  setLying(lying: boolean): void {
    this.#exports.set_lying(Number(lying));
  }
  /** Otherwise the walker walks. */
  setRunning(running: boolean): void {
    this.#exports.set_running(Number(running));
  }
  /** The walker leaves the path in this direction, or turns to it. */
  steer(degrees: number): void {
    this.#exports.steer(degrees);
  }
  backToPath(): void {
    this.#exports.back_to_path();
  }
  get onPath(): boolean {
    return this.#exports.on_path() !== 0;
  }
  blockGps(blocked: boolean): void {
    this.#exports.block_gps(Number(blocked));
  }
  jumpGps(seconds: number): void {
    this.#exports.jump_gps(seconds);
  }
  /** Writes that broke the rules of flash memory. Must stay 0. */
  get illegalWrites(): number {
    return this.#exports.illegal_writes();
  }

  /** Where the walker really is. The device never gets this. */
  get truePlace(): Place {
    return { east: this.#exports.true_east(), north: this.#exports.true_north() };
  }
  get trueDirection(): number {
    return this.#exports.true_direction();
  }
  get trueSteps(): number {
    return this.#exports.true_steps();
  }

  /** The invented footpath, as a place for every few metres. */
  get path(): Place[] {
    const every = 8;
    const { path_length: length, path_east: east, path_north: north } = this.#exports;
    return Array.from({ length: Math.ceil(length() / every) }, (_, i) => ({
      east: east(i * every),
      north: north(i * every),
    }));
  }
  get woods(): Wood[] {
    const chip = this.#exports;
    return Array.from({ length: chip.wood_count() }, (_, i) => ({
      middle: { east: chip.wood_east(i), north: chip.wood_north(i) },
      radius: chip.wood_radius(i),
    }));
  }
  toPlace(latitude: number, longitude: number): Place {
    return {
      east: this.#exports.east_of(latitude, longitude),
      north: this.#exports.north_of(latitude, longitude),
    };
  }

  /** The functions that the device calls instead of real chips. */
  board(deviceMemory: () => WebAssembly.Memory): WebAssembly.ModuleImports {
    const chip = this.#exports;
    const transfer = (size: number): Uint8Array =>
      new Uint8Array(chip.memory.buffer, chip.transfer_address(), size);
    const inDevice = (address: number, size: number): Uint8Array =>
      new Uint8Array(deviceMemory().buffer, address, size);
    const orPowerCut = (result: number): number => {
      if (result === POWER_CUT) throw new PowerCut();
      return result;
    };
    return {
      flash_size: chip.flash_size,
      flash_read: (offset: number, address: number, size: number) => {
        const result = chip.flash_read(offset, size);
        if (result) inDevice(address, size).set(transfer(size));
        return result;
      },
      flash_write: (offset: number, address: number, size: number) => {
        transfer(size).set(inDevice(address, size));
        return orPowerCut(chip.flash_write(offset, size));
      },
      flash_erase: (offset: number) => orPowerCut(chip.flash_erase(offset)),
      team_flash_read: (offset: number, address: number, size: number) => {
        const result = chip.team_flash_read(offset, size);
        if (result) inDevice(address, size).set(transfer(size));
        return result;
      },
      team_flash_write: (offset: number, address: number, size: number) => {
        transfer(size).set(inDevice(address, size));
        return chip.team_flash_write(offset, size);
      },
      team_flash_erase: chip.team_flash_erase,
      radio_send: (address: number, size: number) => {
        transfer(size).set(inDevice(address, size));
        chip.radio_send(size);
      },
      radio_receive: (address: number) => {
        const size = chip.radio_receive();
        inDevice(address, size).set(transfer(size));
        return size;
      },
      radio_use: chip.radio_use,
      sos_down: chip.sos_down,
      select_down: chip.select_down,
      micros: chip.micros,
      pulse_read: (at: number) => {
        const second = chip.pulse_second();
        if (second) new DataView(deviceMemory().buffer).setFloat64(at, chip.pulse_at(), true);
        return second;
      },
      gps_read: (latitude: number, longitude: number) => {
        const satellites = chip.gps_read();
        if (satellites > 0) {
          const position = [chip.gps_latitude(), chip.gps_longitude()] as const;
          const memory = new DataView(deviceMemory().buffer);
          memory.setInt32(latitude, position[0], true);
          memory.setInt32(longitude, position[1], true);
          this.lastFix = this.toPlace(...position);
        }
        return satellites;
      },
      motion_read: (address: number, max: number) => {
        const count = chip.motion_read(max);
        const bytes = transfer(count * SAMPLE_BYTES).slice();
        inDevice(address, bytes.length).set(bytes);
        this.#remember(new Int16Array(bytes.buffer));
        return count;
      },
      compass_read: chip.compass_read,
      uptime: chip.uptime,
      unix_time: chip.unix_time,
    };
  }

  #remember(numbers: Int16Array): void {
    for (let i = 0; i + 2 < numbers.length; i += 3) {
      this.samples.push([numbers[i] ?? 0, numbers[i + 1] ?? 0, numbers[i + 2] ?? 0]);
    }
    this.samples.splice(0, this.samples.length - SAMPLES_SHOWN);
  }
}

/** The device gives a negative number for what is not there. */
const known = (value: number): number | undefined => (value < 0 ? undefined : value);

/** One run of the device, from power on to power off. */
export class Device {
  readonly #exports: DeviceExports;
  readonly #hardware: Hardware;
  #parts: TrackPart[] = [];
  #saved: SavedPlace[] = [];
  #marks: number[] = [];
  #sent: number[] = [];

  /** Throws a PowerCut if the power fails while it starts. */
  constructor(modules: Modules, hardware: Hardware) {
    this.#hardware = hardware;
    const board = {
      ...hardware.board(() => this.#exports.memory),
      on_mark: (slot: number) => {
        this.#marks.push(slot);
      },
      usb_send: (address: number, size: number) => {
        this.#sent.push(...new Uint8Array(this.#exports.memory.buffer, address, size));
      },
      on_part: (slot: number, time: number, ...rest: [set: number, ...number[]]) => {
        // The number of points is not needed: they follow one by one.
        const [clockWasSet, , steps = 0, heading = -1, radius = -1] = rest;
        this.#parts.push({
          slot,
          time,
          clockWasSet: clockWasSet !== 0,
          points: [],
          steps,
          heading: heading < 0 ? undefined : heading,
          radius: radius < 0 ? undefined : radius,
        });
      },
      on_saved: (slot: number, latitude: number, longitude: number) => {
        this.#saved.push({ slot, place: hardware.toPlace(latitude, longitude) });
      },
      on_point: (hasPosition: number, latitude: number, longitude: number) => {
        this.#parts
          .at(-1)
          ?.points.push(hasPosition ? hardware.toPlace(latitude, longitude) : undefined);
      },
    };
    const instance = new WebAssembly.Instance(modules.device, {
      ...systemCalls(modules.device),
      crypto: cryptoFor(() => this.#exports.memory),
      board,
    });
    this.#exports = instance.exports as unknown as DeviceExports;
    this.#exports[INITIALIZE]?.();
    this.#check(this.#exports.boot());
  }

  #check(status: number): void {
    if (status !== 0) throw new Error(`The device reported status ${status}`);
  }

  /** Reads the sensors, and stores the track once there are ten seconds of it. */
  second(): void {
    this.#check(this.#exports.second());
  }

  /** Call 20 times a second. Sends and receives, reads the buttons and draws the screen. */
  poll(): void {
    this.#exports.team_poll();
  }
  get screen(): ScreenPicture {
    const { memory, screen_address: address, screen_is_on: isOn } = this.#exports;
    const size = (SCREEN_WIDTH * SCREEN_HEIGHT) / 8;
    return {
      isOn: isOn() !== 0,
      dots: new Uint8Array(memory.buffer, address(), size).slice(),
    };
  }
  get team(): TeamState {
    const device = this.#exports;
    const mates: Mate[] = [];
    for (let number = 2; number <= device.team_count(); number++)
      mates.push(this.#mate(number));
    const confirmedBy = device.team_confirmed_by();
    return {
      mates,
      sos: sosStates[device.team_sos()] ?? "none",
      confirmedBy: mates.find(({ number }) => number === confirmedBy)?.name,
      sent: device.team_sent(),
      repeated: device.team_repeated(),
      setting: device.team_setting(),
      nextSetting: device.team_next_setting(),
      sharing: {
        active: device.is_sharing() !== 0,
        sent: device.shared_pieces(),
        count: device.pieces_to_share(),
        needed: device.pieces_needed(),
      },
    };
  }
  /** One line of the list of teammates. */
  #mate(number: number): Mate {
    const device = this.#exports;
    const flags = device.team_read(number);
    return {
      number,
      name: this.#text(device.row_name()),
      wasHeard: (flags & 1) !== 0,
      hasPlace: (flags & 2) !== 0,
      place:
        flags & 2
          ? this.#hardware.toPlace(device.row_latitude(), device.row_longitude())
          : undefined,
      age: device.row_age(),
      radius: known(device.row_radius()),
      distance: flags & 4 ? device.row_distance() : undefined,
      direction: device.row_direction(),
      sos: sosStates[device.row_sos()] ?? "none",
      positions: {
        direct: device.row_direct(),
        repaired: device.row_repaired(),
        missing: device.row_missing(),
      },
      trail: Array.from({ length: device.trail_read(number) }, (_, i) => ({
        place: this.#hardware.toPlace(device.trail_latitude(i), device.trail_longitude(i)),
        repaired: device.trail_repaired(i) !== 0,
      })),
    };
  }
  /** Sends the stored route to everyone. Returns false if that cannot be done. */
  shareRoute(): boolean {
    return this.#exports.share_route() !== 0;
  }
  /** A C++ text, which ends at a zero. */
  #text(address: number): string {
    const bytes = new Uint8Array(this.#exports.memory.buffer, address);
    return new TextDecoder().decode(bytes.slice(0, bytes.indexOf(0)));
  }

  /** What was stored since the last call, read back from the flash. The first time all of it. */
  readNew(): { parts: TrackPart[]; saved: SavedPlace[]; marks: number[] } {
    this.#parts = [];
    this.#saved = [];
    this.#marks = [];
    this.#check(this.#exports.read_new());
    return { parts: this.#parts, saved: this.#saved, marks: this.#marks };
  }

  /** The points that are only in memory, and would be lost now. */
  get waiting(): Point[] {
    this.#parts = [];
    this.#exports.show_waiting();
    return this.#parts[0]?.points ?? [];
  }

  /** Saves this place, to go back to. Returns false without a position. */
  savePoint(): boolean {
    return this.#exports.save_point() === 0;
  }

  /** Gives it bytes from the USB cable, and returns what it sends back. */
  overUsb(bytes: Uint8Array): Uint8Array {
    const { memory, usb_address: address, usb_room: room } = this.#exports;
    if (bytes.length > room()) throw new Error("Too much at once");
    new Uint8Array(memory.buffer, address(), bytes.length).set(bytes);
    this.#sent = [];
    this.#exports.usb_receive(bytes.length);
    return Uint8Array.from(this.#sent);
  }
  get isRecording(): boolean {
    return this.#exports.is_recording() !== 0;
  }
  followRoute(): void {
    this.#exports.follow_route();
  }
  /** To the start of the walk (0) or a saved point (1 and up). */
  goBack(target: number, straight: boolean): boolean {
    return this.#exports.go_back(target, Number(straight)) !== 0;
  }
  get guideMode(): GuideMode {
    return guideModes[this.#exports.guide_mode()] ?? "none";
  }
  /** Undefined without a position. */
  get guidance(): Guidance | undefined {
    const device = this.#exports;
    if (!device.guide_read()) return undefined;
    return {
      next: device.guide_next(),
      toNext: device.guide_to_next(),
      toEnd: device.guide_to_end(),
      off: device.guide_off(),
      isOff: device.guide_is_off() !== 0,
      isFinished: device.guide_is_finished() !== 0,
      arrow: device.guide_arrow(),
    };
  }
  /** The route or way back that it follows now. */
  get line(): Place[] {
    const device = this.#exports;
    const origin = this.#hardware.toPlace(device.line_latitude(), device.line_longitude());
    return Array.from({ length: device.line_count() }, (_, i) => ({
      east: origin.east + device.line_east(i),
      north: origin.north + device.line_north(i),
    }));
  }

  /** Where the device thinks it is. */
  get here(): Point {
    if (!this.#exports.has_position()) return undefined;
    return this.#hardware.toPlace(this.#exports.latitude(), this.#exports.longitude());
  }
  /** Of the circle around an estimate. Undefined when GPS gives the position. */
  get radius(): number | undefined {
    return known(this.#exports.radius());
  }
  /** In metres, as the device has learned it. */
  get stepLength(): number {
    return this.#exports.step_length();
  }
  get satellites(): number {
    return this.#exports.satellites();
  }
  /** Since the power came on. */
  /** What the AI model makes of the last seconds of movement. */
  get activity(): Activity {
    return activities[this.#exports.activity()] ?? "unknown";
  }
  get steps(): number {
    return this.#exports.steps();
  }
  /** Degrees from magnetic north. */
  get heading(): number {
    return this.#exports.heading() / 100;
  }
  /** GPS positions that nobody can have reached, since the power came on. */
  get refused(): number {
    return this.#exports.refused();
  }
  get memory(): { capacity: number; free: number; damaged: number } {
    return {
      capacity: this.#exports.capacity(),
      free: this.#exports.free_slots(),
      damaged: this.#exports.damaged_count(),
    };
  }
}
