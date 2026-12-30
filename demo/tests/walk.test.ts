import { expect, test } from "vitest";
import { cutPowerAtRandom } from "../src/sim/hundred-cuts.ts";
import { START_OF_WALK } from "../src/sim/types.ts";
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
const lastTime = (walk: Walk): number => walk.snapshot.parts.at(-1)?.time ?? 0;

test("DEMO-02: the device code records the walk, and the track is close to the path", () => {
  const { snapshot } = walkFor(1200);
  expect(snapshot.parts.length).toBeGreaterThan(115);
  expect(snapshot.used).toBe(snapshot.parts.length + 1);
  const errors = snapshot.errors.filter((error) => error !== undefined);
  expect(errors.length).toBeGreaterThan(590);
  expect(Math.max(...errors)).toBeLessThan(35);
  expect(Math.abs(snapshot.steps.counted - snapshot.steps.real)).toBeLessThan(30);
});

test("the clock of the page is the clock of the device", () => {
  const walk = walkFor(605);
  const { seconds } = walk.snapshot;
  const age = START_OF_WALK + seconds - lastTime(walk);
  expect(age).toBeGreaterThanOrEqual(8);
  expect(age).toBeLessThan(20);
});

test("TT-14: a power cut loses at most ten seconds, and the walk goes on", () => {
  for (let seed = 0; seed < 30; seed++) {
    const walk = walkFor(200 + seed, seed);
    const before = walk.snapshot.parts.length;
    walk.cutPower();
    expect(walk.snapshot.powered).toBe(false);
    expect(walk.snapshot.here).toBeUndefined();
    pass(walk, 60);
    walk.switchOn();
    const { lastRestart, parts, powered } = walk.snapshot;
    expect(powered).toBe(true);
    expect(lastRestart?.broken).toBe(0);
    expect(lastRestart?.lostSeconds).toBeGreaterThan(0);
    expect(lastRestart?.lostSeconds).toBeLessThanOrEqual(10);
    expect(parts.length).toBeGreaterThanOrEqual(before);
    pass(walk, 60);
    expect(walk.snapshot.parts.length).toBeGreaterThan(parts.length + 3);
  }
});

test("TT-14: a hundred random cuts", () => {
  const progress = [...cutPowerAtRandom(modules, 100, seeded(3))].at(-1);
  expect(progress?.cuts).toBe(100);
  expect(progress?.broken).toBe(0);
  expect(progress?.illegalWrites).toBe(0);
  expect(progress?.mostLost).toBeLessThanOrEqual(10);
  expect(progress?.halfWrites).toBeGreaterThan(80);
  expect(progress?.points).toBeGreaterThan(3000);
});

test("without GPS the points have no position, but steps go on", () => {
  const walk = walkFor(100);
  walk.setGpsBlocked(true);
  pass(walk, 40);
  const { here, satellites, parts, fixes } = walk.snapshot;
  expect(here).toBeUndefined();
  expect(satellites).toBe(0);
  expect(fixes.length).toBeLessThan(60);
  expect(parts.at(-1)?.points.every((point) => point === undefined)).toBe(true);
  expect(parts.at(-1)?.steps).toBeGreaterThan(10);
  walk.setGpsBlocked(false);
  pass(walk, 3);
  expect(walk.snapshot.here).toBeDefined();
});

test("a GPS jump is refused and leaves no trace in the track", () => {
  const walk = walkFor(100);
  walk.jumpGps();
  pass(walk, 5);
  expect(walk.snapshot.jumping).toBe(true);
  expect(walk.snapshot.fixes.at(-1)?.refused).toBe(true);
  expect(walk.snapshot.here).toBeUndefined();
  pass(walk, 30);
  expect(walk.snapshot.jumping).toBe(false);
  expect(walk.snapshot.refused).toBe(12);
  expect(walk.snapshot.here).toBeDefined();
  expect(Math.max(...walk.snapshot.errors.map((error) => error ?? 0))).toBeLessThan(30);
});

test("standing still adds no steps", () => {
  const walk = walkFor(100);
  walk.setStanding(true);
  pass(walk, 5);
  const { counted } = walk.snapshot.steps;
  pass(walk, 100);
  expect(walk.snapshot.steps.counted).toBe(counted);
});

test("a full memory keeps what it has", () => {
  const walk = walkFor(10300);
  expect(walk.snapshot.full).toBe(true);
  expect(walk.snapshot.used).toBe(walk.snapshot.capacity);
  expect(walk.snapshot.parts.length).toBe(1023);
});
