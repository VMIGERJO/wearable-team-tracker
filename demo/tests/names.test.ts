import { expect, test } from "vitest";
import { Walk } from "../src/sim/walk.ts";
import { nameBox, overlap, placeNames } from "../src/views/names.ts";
import { modules, seeded } from "./modules.ts";

test("TT-02: a name goes above the square when there is room", () => {
  const mates = [
    { name: "Anna", x: 200, y: 200 },
    { name: "Bram", x: 600, y: 400 },
  ];
  expect(placeNames(mates)).toEqual(["above", "above"]);
});

test("TT-02: the names of teammates who walk together stay apart on the map", () => {
  const walk = new Walk(modules, seeded(1));
  let looked = 0;
  let covered = 0;
  for (let second = 1; second <= 3600; second++) {
    walk.second();
    if (second % 30 > 0) continue;
    const mates = walk.snapshot.team.mates.flatMap(({ name, place }) =>
      place ? [{ name, x: place.east, y: 620 - place.north }] : [],
    );
    const sides = placeNames(mates);
    const boxes = mates.map((mate, i) => nameBox(mate, mate.name, sides[i] ?? "above"));
    looked++;
    if (boxes.some((box, i) => boxes.slice(i + 1).some((other) => overlap(box, other)))) {
      covered++;
    }
  }
  expect(looked).toBe(120);
  expect(covered).toBe(0);
});
