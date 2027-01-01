import { readFileSync } from "node:fs";
import { expect, test } from "vitest";
import { cryptoFor } from "../src/sim/crypto.ts";
import { AIRTIME_ALLOWED_SECONDS, CALLER, type Mate, settings } from "../src/sim/team.ts";
import { Walk } from "../src/sim/walk.ts";
import { modules, seeded } from "./modules.ts";

const walkFor = (seconds: number, seed = 1): Walk => {
  const walk = new Walk(modules, seeded(seed));
  pass(walk, seconds);
  return walk;
};
const pass = (walk: Walk, seconds: number): void => {
  for (let i = 0; i < seconds; i++) walk.second();
};
const until = (walk: Walk, done: () => boolean, most: number): number => {
  let seconds = 0;
  for (; !done() && seconds < most; seconds++) walk.second();
  return seconds;
};
const caller = (walk: Walk): Mate | undefined =>
  walk.snapshot.team.mates.find(({ number }) => number === CALLER);

test("TT-02: the encryption gives the published result, and refuses a changed message", () => {
  // Test case 14 of the GCM specification: a key, nonce and text of zeros.
  const memory = new WebAssembly.Memory({ initial: 1 });
  const aes = cryptoFor(() => memory)["aes_gcm"] as (...numbers: number[]) => number;
  const bytes = new Uint8Array(memory.buffer);
  expect(aes(0, 0, 32, 0, 0, 64, 16, 100)).toBe(1);
  const sealed = bytes.slice(100, 132);
  expect(Buffer.from(sealed).toString("hex")).toBe(
    "cea7403d4d606b6e074ec5d3baf39d18d0d1c8a799996bf0265b98b5d48ab919",
  );
  expect(aes(1, 0, 32, 0, 0, 100, 32, 200)).toBe(1);
  expect(Array.from(bytes.subarray(200, 216))).toEqual(Array.from({ length: 16 }, () => 0));
  bytes[100]! ^= 1;
  expect(aes(1, 0, 32, 0, 0, 100, 32, 200)).toBe(0);
});

test("TT-01: seven teammates are heard, each with a distance, direction and age", () => {
  const walk = walkFor(400);
  const { mates } = walk.snapshot.team;
  expect(mates).toHaveLength(7);
  for (const { wasHeard, place, distance, direction, age, sos } of mates) {
    expect(wasHeard).toBe(true);
    expect(sos).toBe("none");
    const { here } = walk.snapshot;
    const [east, north] = [place!.east - here!.east, place!.north - here!.north];
    expect(Math.abs(distance! - Math.hypot(east, north))).toBeLessThan(1);
    const angle = (Math.atan2(east, north) * 180) / Math.PI - direction;
    expect(Math.abs(((angle + 900) % 360) - 180)).toBeLessThan(2);
    expect(age).toBeLessThan(300);
  }
});

test("TT-03: a radio that is blocked gets older positions, and the airtime stays within the law", () => {
  const walk = walkFor(600);
  walk.setRadioBlocked(true);
  pass(walk, 400);
  expect(Math.min(...walk.snapshot.team.mates.map(({ age }) => age))).toBeGreaterThan(390);
  walk.setRadioBlocked(false);
  pass(walk, 300);
  expect(Math.max(...walk.snapshot.team.mates.map(({ age }) => age))).toBeLessThan(300);
  pass(walk, 3000);
  for (const band of [0, 1] as const) {
    expect(walk.snapshot.airtimeUsed[band]).toBeGreaterThan(1);
    expect(walk.snapshot.airtimeUsed[band]).toBeLessThan(AIRTIME_ALLOWED_SECONDS[band]);
  }
});

test("TT-04: a call for help is confirmed, and a second hold ends it", () => {
  const walk = walkFor(400);
  walk.holdSos();
  pass(walk, 2);
  expect(walk.snapshot.team.sos).toBe("none");
  pass(walk, 3);
  expect(walk.snapshot.team.sos).toBe("calling");
  expect(until(walk, () => walk.snapshot.team.sos === "confirmed", 120)).toBeLessThan(120);
  expect(walk.snapshot.team.confirmedBy).toBeDefined();
  walk.holdSos();
  pass(walk, 5);
  expect(walk.snapshot.team.sos).toBe("ended");
});

test("TT-04: a blocked radio keeps calling, also after a power cut", () => {
  const walk = walkFor(400);
  walk.setRadioBlocked(true);
  walk.holdSos();
  pass(walk, 100);
  expect(walk.snapshot.team.sos).toBe("calling");
  walk.cutPower();
  expect(walk.snapshot.team.sos).toBe("none");
  walk.switchOn();
  walk.setRadioBlocked(false);
  pass(walk, 1);
  expect(walk.snapshot.team.sos).toBe("calling");
  expect(until(walk, () => walk.snapshot.team.sos === "confirmed", 200)).toBeLessThan(200);
});

test("TT-04: the call of a teammate shows until it ends", () => {
  const walk = walkFor(400);
  walk.setMateCalls(true);
  expect(until(walk, () => caller(walk)?.sos === "confirmed", 200)).toBeLessThan(200);
  walk.setMateCalls(false);
  expect(until(walk, () => caller(walk)?.sos === "ended", 200)).toBeLessThan(200);
});

test("TT-02: a message that is sent again is refused", () => {
  const walk = walkFor(600);
  const before = walk.snapshot.team.mates[0]!;
  walk.repeatMessage();
  pass(walk, 3);
  expect(walk.snapshot.team.repeated).toBe(1);
  expect(walk.snapshot.repeating).toBe(true);
  const after = walk.snapshot.team.mates[0]!;
  // Nothing of the old message shows: this is still the same position, or a newer one.
  expect(after.age).toBeLessThanOrEqual(before.age + 3);
  pass(walk, 100);
  expect(walk.snapshot.repeating).toBe(false);
});

test("TT-02: the device knows its team after a power cut, and hears everyone again", () => {
  const walk = walkFor(400);
  walk.cutPower();
  pass(walk, 30);
  walk.switchOn();
  pass(walk, 1);
  expect(walk.snapshot.team.mates.map(({ name }) => name)).toContain("Femke");
  pass(walk, 330);
  expect(walk.snapshot.team.mates.every(({ wasHeard }) => wasHeard)).toBe(true);
  expect(walk.snapshot.team.sent).toBeGreaterThan(3);
});

test("TT-05: weak signals make the team change its setting, and it changes back later", () => {
  const walk = walkFor(400);
  expect(walk.snapshot.team.setting).toBe(0);
  walk.setWeakSignals(true);
  expect(until(walk, () => walk.snapshot.team.setting > 0, 1800)).toBeLessThan(1800);
  walk.setWeakSignals(false);
  expect(until(walk, () => walk.snapshot.team.setting === 0, 3 * 3600)).toBeLessThan(3 * 3600);
});

test("TT-06: lost positions are filled in from a later message, and show in the trail", () => {
  const walk = walkFor(400);
  const repaired = (): number =>
    walk.snapshot.team.mates.reduce((sum, { positions }) => sum + positions.repaired, 0);
  expect(repaired()).toBe(0);
  walk.setWeakSignals(true);
  pass(walk, 600);
  expect(repaired()).toBeGreaterThan(5);
  const points = walk.snapshot.team.mates.flatMap(({ trail }) => trail);
  expect(points.some((point) => point.repaired)).toBe(true);
  expect(points.some((point) => !point.repaired)).toBe(true);
});

test("TT-07: everyone gets the route by radio", () => {
  const walk = walkFor(400);
  expect(walk.snapshot.matesWithRoute).toBe(0);
  walk.shareRoute();
  pass(walk, 1);
  const { count, needed } = walk.snapshot.team.sharing;
  expect(count).toBeGreaterThan(needed);
  expect(until(walk, () => !walk.snapshot.team.sharing.active, 600)).toBeLessThan(600);
  pass(walk, 2);
  expect(walk.snapshot.matesWithRoute).toBe(7);
  walk.shareRoute();
  expect(walk.snapshot.matesWithRoute).toBe(0);
});

test("TT-07: a power cut stops the sending, and it can start again", () => {
  const walk = walkFor(400);
  walk.shareRoute();
  pass(walk, 60);
  walk.cutPower();
  walk.switchOn();
  pass(walk, 1);
  expect(walk.snapshot.team.sharing.active).toBe(false);
  walk.shareRoute();
  pass(walk, 1);
  expect(walk.snapshot.team.sharing.active).toBe(true);
});

test("TT-05: the page shows the same radio settings as the code uses", () => {
  const code = readFileSync(
    new URL("../../core/include/team_tracker/team_radio.hpp", import.meta.url),
    "utf8",
  );
  const rows = [...code.matchAll(/\{([\d']+), Band::k(\w+), (\d+), \{(\d+)\}\}/g)].map(
    ([, hertz = "", band, decibels, factor]) => ({
      megahertz: Number(hertz.replaceAll("'", "")) / 1e6,
      band: band === "Usual" ? 0 : 1,
      milliwatts: Math.round(10 ** (Number(decibels) / 10)),
      factor: Number(factor),
    }),
  );
  expect(rows).toEqual(
    settings.map(({ megahertz, band, milliwatts, factor }) => ({
      megahertz,
      band,
      milliwatts,
      factor,
    })),
  );
});
