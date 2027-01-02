import { expect, test } from "vitest";
import { Walk } from "../src/sim/walk.ts";
import { pixelsOf } from "../src/views/TrackerScreen.tsx";
import { modules, seeded } from "./modules.ts";

const pass = (walk: Walk, seconds: number): void => {
  for (let i = 0; i < seconds; i++) walk.second();
};
const walkFor = (seconds: number): Walk => {
  const walk = new Walk(modules, seeded(1));
  pass(walk, seconds);
  return walk;
};
/** The first press only lights the screen. */
const pressTimes = (walk: Walk, times: number): void => {
  for (let i = 0; i < times; i++) walk.pressSelect(false);
};

test("TT-17: the screen goes dark after 30 seconds, and a press lights it", () => {
  const walk = walkFor(300);
  expect(walk.snapshot.screen?.isOn).toBe(false);
  walk.pressSelect(false);
  expect(walk.snapshot.screen?.isOn).toBe(true);
  expect(walk.snapshot.watching).toBe(true);
  pass(walk, 25);
  expect(walk.snapshot.screen?.isOn).toBe(true);
  pass(walk, 10);
  expect(walk.snapshot.screen?.isOn).toBe(false);
  expect(walk.snapshot.watching).toBe(false);
});

test("TT-01: each press shows another page, and the dots come from the device", () => {
  const walk = walkFor(300);
  const pictures = new Set<string>();
  pressTimes(walk, 1);
  for (let i = 0; i < 5; i++) {
    pressTimes(walk, 1);
    pictures.add(walk.snapshot.screen!.dots.join());
  }
  expect(pictures.size).toBe(5);
  const pixels = pixelsOf(walk.snapshot.screen);
  const lit = pixels.filter((value, i) => i % 4 === 0 && value > 100).length;
  expect(lit).toBeGreaterThan(100);
  expect(lit).toBeLessThan(3000);
  expect(pixelsOf(undefined).some((value, i) => i % 4 === 0 && value > 100)).toBe(false);
});

test("TT-09: holding the button on the page for the way back makes the walker turn around", () => {
  const walk = walkFor(300);
  const before = walk.snapshot.guidance!;
  expect(walk.snapshot.mode).toBe("route");
  // Lights the screen, then the teammates, the walk and the way back to the start.
  pressTimes(walk, 4);
  walk.pressSelect(true);
  expect(walk.snapshot.mode).toBe("back");
  expect(walk.snapshot.walker).toBe("guided");
  expect(walk.snapshot.line.length).toBeGreaterThan(5);
  pass(walk, 400);
  expect(walk.snapshot.walker).toBe("arrived");
  expect(before.isFinished).toBe(false);
});

test("TT-08: holding the button on the route page ends the guiding, and begins it again", () => {
  const walk = walkFor(300);
  pressTimes(walk, 1);
  walk.pressSelect(true);
  expect(walk.snapshot.mode).toBe("none");
  expect(walk.snapshot.walker).toBe("path");
  pass(walk, 20);
  walk.pressSelect(true);
  expect(walk.snapshot.mode).toBe("route");
  expect(walk.snapshot.guidance).toBeDefined();
});

test("TT-08: a wrong turn lights the screen", () => {
  const walk = walkFor(300);
  walk.takeWrongTurn();
  for (let i = 0; i < 300 && !walk.snapshot.guidance?.isOff; i++) walk.second();
  pass(walk, 2);
  expect(walk.snapshot.screen?.isOn).toBe(true);
});

test("TT-14: without power there is no screen, and it lights when the power is back", () => {
  const walk = walkFor(300);
  walk.pressSelect(false);
  walk.cutPower();
  expect(walk.snapshot.screen).toBeUndefined();
  walk.pressSelect(false);
  expect(walk.snapshot.screen).toBeUndefined();
  walk.switchOn();
  walk.second();
  expect(walk.snapshot.screen?.isOn).toBe(true);
});
