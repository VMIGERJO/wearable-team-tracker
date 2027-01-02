import { afterEach, expect, test, vi } from "vitest";
import { offset, othersOf, ownOf } from "../src/app/geometry.ts";
import { Live, type LiveState, TeamSetup } from "../src/app/live.ts";
import { problemWith, readTeam } from "../src/app/messages.ts";
import { ago, walking } from "../src/shared/format.ts";
import { PluggedTracker } from "./port.ts";

/** The browser shows one tracker at a time, the one that is plugged in. */
function plugIn(tracker: PluggedTracker): void {
  const port = tracker.port();
  vi.stubGlobal("navigator", {
    serial: {
      requestPort: () => Promise.resolve(port),
      getPorts: () => Promise.resolve(tracker.isIn ? [port] : []),
    },
  });
}
afterEach(() => {
  vi.unstubAllGlobals();
});

function liveOf(): { live: Live; now: () => LiveState } {
  let state!: LiveState;
  const live = new Live((next) => {
    state = next;
  });
  return { live, now: () => state };
}

test("TT-01: the app shows the same team as the tracker", async () => {
  const tracker = new PluggedTracker();
  tracker.joinInventedTeam();
  tracker.pass(400);
  plugIn(tracker);
  const { live, now } = liveOf();
  await live.connect();
  const team = now().team!;
  expect(now()).toMatchObject({ isConnected: true, isCableIn: true });
  expect(ownOf(team)?.name).toBe("You");
  const others = othersOf(team, 0);
  const { mates } = tracker.device.team;
  expect(others.map(({ name }) => name)).toEqual(mates.map(({ name }) => name));
  for (const [i, { age, distance, direction, sos }] of others.entries()) {
    const mate = mates[i]!;
    expect(age).toBe(mate.age);
    expect(sos).toBe("none");
    expect(Math.abs(distance! - mate.distance!)).toBeLessThan(2);
    expect(Math.abs(((direction - mate.direction + 540) % 360) - 180)).toBeLessThan(1);
  }
  expect(othersOf(team, 30)[0]!.age).toBe(others[0]!.age + 30);
  await live.disconnect();
  expect(now().isConnected).toBe(false);
});

test("TT-10: the app shows when its own tracker estimates its position", async () => {
  const tracker = new PluggedTracker();
  tracker.joinInventedTeam();
  tracker.pass(300);
  plugIn(tracker);
  tracker.hardware.blockGps(true);
  tracker.pass(100);
  const { live, now } = liveOf();
  await live.connect();
  const own = ownOf(now().team!);
  expect(own?.spot).toBeDefined();
  expect(own?.radius).toBe(Math.ceil(tracker.device.radius!));
  expect(othersOf(now().team!, 0).every(({ radius }) => radius === undefined)).toBe(true);
  await live.disconnect();
});

test("TT-04: the app shows a call for help, and who confirmed the own one", async () => {
  const tracker = new PluggedTracker();
  tracker.joinInventedTeam();
  tracker.pass(300);
  tracker.hardware.setCalling(3, true);
  tracker.hardware.pressSos(true);
  tracker.pass(4);
  tracker.hardware.pressSos(false);
  tracker.pass(100);
  plugIn(tracker);
  const { live, now } = liveOf();
  await live.connect();
  const team = now().team!;
  expect(othersOf(team, 0).find(({ number }) => number === 3)?.sos).toBe("confirmed");
  expect(ownOf(team)?.sos).toBe("confirmed");
  expect(team.confirmedBy).toBe(tracker.device.team.confirmedBy);
  await live.disconnect();
});

test("TT-01: after a pulled cable the app goes on by itself", { timeout: 20_000 }, async () => {
  const tracker = new PluggedTracker();
  plugIn(tracker);
  const { live, now } = liveOf();
  await live.connect();
  expect(now().team).toBeUndefined();
  tracker.pull();
  await vi.waitFor(() => expect(now().isCableIn).toBe(false), { timeout: 5000 });
  expect(now().isConnected).toBe(true);
  tracker.joinInventedTeam();
  tracker.isIn = true;
  await vi.waitFor(() => expect(now().team?.members).toHaveLength(8), { timeout: 8000 });
  expect(now().isCableIn).toBe(true);
  await live.disconnect();
});

test("a port that is no tracker ends with an error", { timeout: 20_000 }, async () => {
  const tracker = new PluggedTracker();
  tracker.isIn = false;
  plugIn(tracker);
  const { live, now } = liveOf();
  await expect(live.connect()).rejects.toThrow("does not answer");
  expect(now().isConnected).toBe(false);
});

test(
  "TT-01: the app says when another page uses the tracker",
  { timeout: 20_000 },
  async () => {
    const tracker = new PluggedTracker();
    tracker.joinInventedTeam();
    tracker.isTaken = true;
    plugIn(tracker);
    const { live, now } = liveOf();
    await expect(live.connect()).rejects.toThrow("Close other pages");
    await expect(new TeamSetup(["Anna", "Bram"]).setUp(1)).rejects.toThrow("Close other pages");
    tracker.isTaken = false;
    await live.connect();
    expect(now()).toMatchObject({ isCableIn: true, isTaken: false });
    // The other page can be faster after the cable was out.
    tracker.isTaken = true;
    tracker.pull();
    tracker.isIn = true;
    await vi.waitFor(() => expect(now()).toMatchObject({ isCableIn: false, isTaken: true }), {
      timeout: 8000,
    });
    tracker.isTaken = false;
    await vi.waitFor(() => expect(now()).toMatchObject({ isCableIn: true, isTaken: false }), {
      timeout: 8000,
    });
    await live.disconnect();
  },
);

test("TT-02: every tracker gets the same new key and names, and its own number", async () => {
  const keyOf = (message: Uint8Array): string => message.subarray(3, 35).join();
  const keys: string[] = [];
  for (let round = 0; round < 2; round++) {
    const setup = new TeamSetup(["Anna", "Zoë"]);
    const trackers = [new PluggedTracker(1), new PluggedTracker(2)];
    for (const [i, tracker] of trackers.entries()) {
      plugIn(tracker);
      expect(await setup.setUp(i + 1)).toBe(true);
      expect(setup.isDone(i + 1)).toBe(true);
      expect(tracker.setups.at(-1)?.[2]).toBe(i + 1);
    }
    const [anna, zoe] = trackers;
    expect(anna!.device.team.mates.map(({ name }) => name)).toEqual(["Zoë"]);
    expect(keyOf(zoe!.setups[0]!)).toBe(keyOf(anna!.setups[0]!));
    keys.push(keyOf(anna!.setups[0]!));
  }
  expect(keys[0]).not.toBe(keys[1]);
});

test("TT-02: one tracker can't be two members", async () => {
  const setup = new TeamSetup(["Anna", "Bram"]);
  plugIn(new PluggedTracker(1));
  await setup.setUp(1);
  await expect(setup.setUp(2)).rejects.toThrow("already set up for Anna");
  expect(setup.isDone(2)).toBe(false);
  // Again for the same member is fine, for example after a doubt about the cable.
  expect(await setup.setUp(1)).toBe(true);
});

test("the names of a team are checked before a tracker is connected", () => {
  expect(problemWith(["Anna", "Bram"])).toBeUndefined();
  expect(problemWith(["Anna"])).toContain("at least two");
  expect(problemWith(Array.from({ length: 10 }, (_, i) => `M${i}`))).toContain("at most 9");
  expect(problemWith(["Anna", "Anna"])).toContain("same name");
  expect(problemWith(["Anna", "Maximiliaan-X"])).toContain("too long");
});

test("a tracker without a team says so", () => {
  expect(readTeam(Uint8Array.of(0, 0, 0, 0))).toBeUndefined();
});

test("distances on the map", () => {
  const ghent = { latitude: 51.05, longitude: 3.72 };
  const { east, north } = offset(ghent, { latitude: 51.06, longitude: 3.73 });
  expect(north).toBeCloseTo(1112, 0);
  expect(east).toBeCloseTo(699, 0);
  const across = offset(
    { latitude: 0, longitude: 179.99 },
    { latitude: 0, longitude: -179.99 },
  );
  expect(across.east).toBeCloseTo(2224, 0);
  expect([walking(33), walking(994), walking(996), walking(1234)]).toEqual([
    "35 m",
    "990 m",
    "1.0 km",
    "1.2 km",
  ]);
  expect([ago(99), ago(100), ago(7200)]).toEqual(["99 s ago", "2 min ago", "2 h ago"]);
});
