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

const estimateError = (walk: Walk): number => walk.snapshot.estimates.at(-1)?.error ?? Infinity;

test("TT-10: without GPS the track goes on as an estimate, inside a circle that grows", () => {
  const walk = walkFor(600);
  expect(walk.snapshot.radius).toBeUndefined();
  walk.setGpsBlocked(true);
  let radius = 0;
  for (let i = 0; i < 300; i++) {
    walk.second();
    expect(walk.snapshot.radius).toBeGreaterThanOrEqual(radius);
    radius = walk.snapshot.radius ?? 0;
    expect(estimateError(walk)).toBeLessThan(radius);
  }
  const { satellites, parts, errors, fixes, stepLength } = walk.snapshot;
  expect(satellites).toBe(0);
  expect(fixes).toHaveLength(0);
  expect(errors.at(-1)).toBeUndefined();
  expect(stepLength).toBeCloseTo(0.72, 1);
  expect(parts.at(-1)?.radius).toBeGreaterThan(40);
  expect(parts.at(-1)?.points.every(Boolean)).toBe(true);
  walk.setGpsBlocked(false);
  pass(walk, 20);
  expect(walk.snapshot.radius).toBeUndefined();
  expect(walk.snapshot.parts.at(-1)?.radius).toBeUndefined();
});

test("TT-10: after a restart without GPS there is no estimate", () => {
  const walk = walkFor(300);
  walk.setGpsBlocked(true);
  walk.cutPower();
  walk.switchOn();
  pass(walk, 60);
  expect(walk.snapshot.here).toBeUndefined();
  expect(walk.snapshot.parts.at(-1)?.points.every((point) => point === undefined)).toBe(true);
  expect(walk.snapshot.parts.at(-1)?.steps).toBeGreaterThan(10);
});

test("TT-10: a GPS jump is refused, and the estimate takes its place", () => {
  const walk = walkFor(300);
  walk.jumpGps();
  pass(walk, 5);
  expect(walk.snapshot.jumping).toBe(true);
  expect(walk.snapshot.fixes.at(-1)?.refused).toBe(true);
  expect(estimateError(walk)).toBeLessThan(30);
  pass(walk, 30);
  expect(walk.snapshot.jumping).toBe(false);
  expect(walk.snapshot.refused).toBe(12);
  expect(walk.snapshot.radius).toBeUndefined();
  expect(Math.max(...walk.snapshot.errors.map((error) => error ?? 0))).toBeLessThan(30);
});

test("TT-10: the arrow leads back to the start without GPS", () => {
  const walk = walkFor(700);
  const start = walk.world.path[0]!;
  walk.setGpsBlocked(true);
  walk.goBack(0, false);
  until(walk, () => walk.snapshot.walker === "arrived", 1500);
  const { real, radius } = walk.snapshot;
  const off = Math.hypot(real.place.east - start.east, real.place.north - start.north);
  expect(walk.snapshot.walker).toBe("arrived");
  expect(off).toBeLessThan((radius ?? 0) + 15);
  expect(off).toBeLessThan(150);
});

test("standing still adds no steps", () => {
  const walk = walkFor(100);
  walk.setDoing("upright");
  pass(walk, 5);
  const { counted } = walk.snapshot.steps;
  pass(walk, 100);
  expect(walk.snapshot.steps.counted).toBe(counted);
});

test("TT-12: the tracker tells what the walker does", () => {
  const walk = walkFor(60);
  for (const doing of ["running", "lying", "walking", "upright", "walking"] as const) {
    walk.setDoing(doing);
    pass(walk, 60);
    const { activity, activityLog } = walk.snapshot;
    expect(activity).toBe(doing);
    // The first seconds still have some of what the walker did before.
    const late = activityLog.slice(-55);
    expect(late.every(({ real }) => real === doing)).toBe(true);
    expect(late.filter(({ recognised }) => recognised === doing).length).toBeGreaterThan(52);
  }
});

test("TT-12: after a power cut the tracker first has to see some steps again", () => {
  const walk = walkFor(100);
  walk.cutPower();
  walk.setDoing("lying");
  walk.switchOn();
  pass(walk, 60);
  expect(walk.snapshot.activity).toBe("unknown");
  walk.setDoing("walking");
  pass(walk, 20);
  expect(walk.snapshot.activity).toBe("walking");
});

test("a full memory keeps what it has", () => {
  const walk = walkFor(10300);
  expect(walk.snapshot.full).toBe(true);
  expect(walk.snapshot.used).toBe(walk.snapshot.capacity);
  expect(walk.snapshot.parts.length).toBe(1023);
});

const farthest = (walk: Walk): number => {
  const { place } = walk.snapshot.real;
  return Math.min(
    ...walk.world.path.map((spot) =>
      Math.hypot(spot.east - place.east, spot.north - place.north),
    ),
  );
};
const until = (walk: Walk, done: () => boolean, most: number): number => {
  let seconds = 0;
  for (; !done() && seconds < most; seconds++) walk.second();
  return seconds;
};

test("TT-08: the device follows the route, counts down, and begins again after the finish", () => {
  const walk = walkFor(60);
  const first = walk.snapshot.guidance!;
  expect(walk.snapshot.mode).toBe("route");
  expect(first.toEnd).toBeGreaterThan(2300);
  pass(walk, 60);
  expect(first.toNext - walk.snapshot.guidance!.toNext).toBeGreaterThan(50);
  let warnings = 0;
  let finished = 0;
  for (let i = 0; i < 2200; i++) {
    walk.second();
    warnings += Number(walk.snapshot.guidance?.isOff);
    finished += Number(walk.snapshot.guidance?.isFinished);
  }
  expect(warnings).toBe(0);
  expect(finished).toBeGreaterThan(30);
  expect(finished).toBeLessThan(90);
  expect(walk.snapshot.guidance!.isFinished).toBe(false);
});

test("TT-08: after a wrong turn the device warns, and its arrow leads back to the path", () => {
  for (let seed = 0; seed < 12; seed++) {
    const walk = walkFor(250 + 130 * seed, seed);
    walk.takeWrongTurn();
    expect(until(walk, () => walk.snapshot.guidance!.isOff, 150)).toBeLessThan(150);
    expect(farthest(walk)).toBeGreaterThan(20);
    until(walk, () => walk.snapshot.walker === "path", 200);
    pass(walk, 40);
    expect(walk.snapshot.walker).toBe("path");
    expect(farthest(walk)).toBeLessThan(6);
  }
});

test("TT-09: the arrow leads back to the start, and then to the route again", () => {
  const walk = walkFor(700);
  const start = walk.world.path[0]!;
  walk.goBack(0, false);
  expect(walk.snapshot.mode).toBe("back");
  expect(walk.snapshot.line.length).toBeGreaterThan(50);
  until(walk, () => walk.snapshot.walker === "arrived", 1200);
  const { place } = walk.snapshot.real;
  expect(Math.hypot(place.east - start.east, place.north - start.north)).toBeLessThan(35);
  pass(walk, 30);
  expect(walk.snapshot.real.place).toEqual(place);
  walk.followRoute();
  pass(walk, 60);
  expect(walk.snapshot.walker).toBe("path");
  expect(walk.snapshot.real.place).not.toEqual(place);
});

test("TT-09: a saved place survives a power cut, and both ways lead to it", () => {
  for (const straight of [false, true]) {
    const walk = walkFor(300, 4);
    walk.savePlace();
    const { place } = walk.snapshot.real;
    pass(walk, 300);
    walk.cutPower();
    walk.switchOn();
    expect(walk.snapshot.brokenEver).toBe(0);
    expect(walk.snapshot.saved).toHaveLength(1);
    expect(walk.snapshot.torn).toHaveLength(1);
    pass(walk, 20);
    walk.goBack(1, straight);
    until(walk, () => walk.snapshot.walker === "arrived", 900);
    const { place: end } = walk.snapshot.real;
    expect(Math.hypot(place.east - end.east, place.north - end.north)).toBeLessThan(35);
  }
});

test("a guided walker waits without an arrow", () => {
  const walk = walkFor(400);
  walk.goBack(0, false);
  pass(walk, 60);
  walk.setGpsBlocked(true);
  walk.cutPower();
  const { place } = walk.snapshot.real;
  pass(walk, 30);
  expect(walk.snapshot.real.place).toEqual(place);
  walk.switchOn();
  pass(walk, 30);
  // There is no place to start an estimate from.
  expect(walk.snapshot.real.place).toEqual(place);
  walk.setGpsBlocked(false);
  // The device has forgotten the way back, so it leads to the route.
  pass(walk, 120);
  expect(walk.snapshot.mode).toBe("route");
  expect(walk.snapshot.walker).toBe("path");
});

test("TT-10: a wrong turn is noticed without GPS, only later", () => {
  const walk = walkFor(600);
  walk.setGpsBlocked(true);
  pass(walk, 60);
  walk.takeWrongTurn();
  expect(until(walk, () => walk.snapshot.guidance!.isOff, 250)).toBeLessThan(250);
  until(walk, () => walk.snapshot.walker === "path", 400);
  expect(walk.snapshot.walker).toBe("path");
});
