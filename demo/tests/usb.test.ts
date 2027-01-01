import { expect, test } from "vitest";
import { pack, unpack } from "../src/usb/frame.ts";
import { Walk } from "../src/sim/walk.ts";
import { modules, seeded } from "./modules.ts";

const walkFor = (seconds: number, seed = 1): Walk => {
  const walk = new Walk(modules, seeded(seed));
  for (let i = 0; i < seconds; i++) walk.second();
  return walk;
};
const pass = (walk: Walk, seconds: number): void => {
  for (let i = 0; i < seconds; i++) walk.second();
};

test("TT-13: a frame is the same as on the device", () => {
  // The same bytes as in ../../tests/frame_test.cpp.
  expect([...pack([1, 7])]).toEqual([0, 7, 1, 7, 0x1d, 0xb6, 0xa6, 0xc6, 0]);
  for (const size of [1, 249, 250, 254, 255, 600]) {
    const message = Array.from({ length: size }, (_, i) => (i * 7) % 256);
    expect([...(unpack(pack(message).slice(1, -1)) ?? [])]).toEqual(message);
  }
  expect(unpack(Uint8Array.from([7, 1, 8, 0x1d, 0xb6, 0xa6, 0xc6]))).toBeUndefined();
});

test("TT-13: the route comes over USB and is still there after a power cut", () => {
  const walk = walkFor(300);
  expect(walk.snapshot.usb.routeBytes).toBe(774);
  const { line } = walk.snapshot;
  walk.cutPower();
  walk.switchOn();
  pass(walk, 20);
  expect(walk.snapshot.mode).toBe("route");
  expect(walk.snapshot.line).toEqual(line);
});

test("TT-13: a copy goes on after the cable was pulled, and the tracker can be erased", () => {
  const walk = walkFor(2000);
  walk.plugIn();
  expect(walk.snapshot.usb.canErase).toBe(false);
  walk.copyWalks();
  pass(walk, 20);
  const [half] = walk.snapshot.usb.walks;
  expect(half?.received).toBeGreaterThan(0);
  expect(half?.received).toBeLessThan(half?.slots ?? 0);
  walk.pullCable();
  pass(walk, 30);
  walk.plugIn();
  expect(walk.snapshot.usb.walks).toEqual([half]);
  pass(walk, 90);
  const { usb, parts, recording } = walk.snapshot;
  expect(recording).toBe(false);
  expect(usb).toMatchObject({ copying: false, canErase: true });
  expect(usb.walks[0]?.received).toBe(usb.walks[0]?.slots);
  // The start and the end of the walk have a slot too.
  expect(usb.walks[0]?.slots).toBe(parts.length + 2);

  walk.eraseWalks();
  expect(walk.snapshot).toMatchObject({ parts: [], used: 0, recording: false });
  walk.pullCable();
  pass(walk, 100);
  expect(walk.snapshot.recording).toBe(true);
  expect(walk.snapshot.parts.length).toBeGreaterThan(0);
  expect(walk.snapshot.torn).toEqual([]);
});

test("TT-13: a walk recorded after the copy is not erased", () => {
  const walk = walkFor(300);
  walk.plugIn();
  walk.copyWalks();
  pass(walk, 90);
  walk.pullCable();
  pass(walk, 100);
  walk.plugIn();
  expect(walk.snapshot.usb.canErase).toBe(false);
  walk.eraseWalks();
  expect(walk.snapshot.parts.length).toBeGreaterThan(30);
  walk.copyWalks();
  pass(walk, 90);
  expect(walk.snapshot.usb.walks.map(({ number }) => number)).toEqual([1, 2]);
  expect(walk.snapshot.usb.canErase).toBe(true);
});

test("TT-13: a full memory can be copied and erased", () => {
  const walk = walkFor(11_000);
  expect(walk.snapshot.full).toBe(true);
  walk.plugIn();
  walk.copyWalks();
  pass(walk, 100);
  walk.eraseWalks();
  expect(walk.snapshot).toMatchObject({ full: false, used: 0 });
});

test("TT-13: the power can fail with the cable in", () => {
  const walk = walkFor(300);
  walk.plugIn();
  walk.copyWalks();
  pass(walk, 2);
  walk.cutPower();
  expect(walk.snapshot).toMatchObject({ powered: false, usb: { connected: false } });
  walk.switchOn();
  pass(walk, 30);
  expect(walk.snapshot.brokenEver).toBe(0);
  expect(walk.snapshot.torn.length).toBeLessThanOrEqual(1);
});
