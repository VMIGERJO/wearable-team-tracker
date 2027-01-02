import { readFileSync } from "node:fs";
import { expect, test } from "vitest";
import { boards } from "../src/views/boards.ts";
import { areas, order, partNames, phoneAreas, viewOf } from "../src/views/views.ts";
import { trackLines } from "../src/views/WalkMap.tsx";
import type { TrackPart } from "../src/sim/types.ts";

const read = (path: string): string => readFileSync(new URL(path, import.meta.url), "utf8");
const wide = read("../src/diagram/team-tracker.svg");
const phone = read("../src/diagram/team-tracker-phone.svg");

test("every part has its own address", () => {
  for (const part of order) expect(viewOf(`#${part}`)).toBe(part);
});

test("an unknown address shows the overview", () => {
  expect(viewOf("")).toBe("overview");
  expect(viewOf("#overview")).toBe("overview");
  expect(viewOf("#something")).toBe("overview");
});

test("DEMO-08: every part has an area, and its name is in both drawings", () => {
  for (const part of order) {
    expect(areas[part]).toMatch(/^M.*z$/);
    expect(phoneAreas[part]).toMatch(/^M.*z$/);
    expect(wide).toContain(`>${partNames[part]}<`);
    expect(phone).toContain(`>${partNames[part]}<`);
  }
});

test("DEMO-10: both drawings have the same parts and live texts", () => {
  const names = (svg: string): string[] =>
    [...svg.matchAll(/data-(?:part|live|name)="[^"]*"/g)].map(([name]) => name).toSorted();
  expect(names(phone)).toEqual(names(wide));
});

test("DEMO-10: the phone drawing is 390 wide and at most 280 high", () => {
  const [, width, height] = /viewBox="0 0 (\d+) (\d+)"/.exec(phone) ?? [];
  expect(Number(width)).toBe(390);
  expect(Number(height)).toBeLessThanOrEqual(280);
});

test("TT-15: the table of boards has the parts that the code has", () => {
  for (const { folder, name, parts } of boards) {
    const code = read(`../../boards/${folder}/board.hpp`);
    expect(code).toContain(`"${name}"`);
    const listed = [...code.matchAll(/^ {4}(true|false),/gm)].map(
      ([, value]) => value === "true",
    );
    expect(listed).toEqual([...parts]);
  }
});

test("the track on the map has a gap where the power or the position was missing", () => {
  const place = { east: 1, north: 2 };
  const part = (time: number, points: TrackPart["points"], radius?: number): TrackPart => ({
    slot: 0,
    time,
    clockWasSet: true,
    points,
    steps: 0,
    heading: undefined,
    radius,
  });
  expect(trackLines([part(0, [place, place]), part(4, [place])])).toHaveLength(1);
  expect(trackLines([part(0, [place, place]), part(60, [place])])).toHaveLength(2);
  expect(trackLines([part(0, [place, undefined, place])])).toHaveLength(2);
  const mixed = trackLines([part(0, [place]), part(2, [place, place], 20), part(6, [place])]);
  expect(mixed.map(({ isEstimated, places }) => [isEstimated, places.length])).toEqual([
    [false, 1],
    [true, 4],
    [false, 1],
  ]);
});
