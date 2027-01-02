/** A spot on the map, with y downwards. */
export interface Spot {
  x: number;
  y: number;
}

type Named = Spot & { name: string };

export type Side = "above" | "below" | "right" | "left";

interface Box {
  left: number;
  right: number;
  top: number;
  bottom: number;
}

/** In the order of preference. */
const sides: readonly Side[] = ["above", "below", "right", "left"];
/** Half the square of a teammate, with a small margin. */
const SQUARE = 18;
const LETTER = 20;

const squareAt = ({ x, y }: Spot): Box => ({
  left: x - SQUARE,
  right: x + SQUARE,
  top: y - SQUARE,
  bottom: y + SQUARE,
});

/** The space that a name takes, in the largest letters that the map uses. */
export function nameBox({ x, y }: Spot, name: string, side: Side): Box {
  const width = name.length * LETTER;
  switch (side) {
    case "above":
      return { left: x - width / 2, right: x + width / 2, top: y - 52, bottom: y - 18 };
    case "below":
      return { left: x - width / 2, right: x + width / 2, top: y + 20, bottom: y + 56 };
    case "right":
      return { left: x + 22, right: x + 22 + width, top: y - 16, bottom: y + 20 };
    case "left":
      return { left: x - 22 - width, right: x - 22, top: y - 16, bottom: y + 20 };
  }
}

export const overlap = (a: Box, b: Box): boolean =>
  a.left < b.right && b.left < a.right && a.top < b.bottom && b.top < a.bottom;

/** The side where a name stays clear of the other names and, if possible, of the squares. */
function bestSide(
  mate: Named,
  names: readonly Box[],
  squares: readonly Box[],
): { side: Side; box: Box } {
  const choices = sides.map((side) => {
    const box = nameBox(mate, mate.name, side);
    const count = (others: readonly Box[]): number =>
      others.filter((other) => overlap(box, other)).length;
    // Two names through each other can't be read. Half a square can still be seen.
    return { side, box, covered: count(names) * 10 + count(squares) };
  });
  return choices.reduce((best, choice) => (choice.covered < best.covered ? choice : best));
}

/** A side for each name. The second round lets a name move away from those placed after it. */
export function placeNames(mates: readonly Named[]): Side[] {
  const placed: { side: Side; box: Box }[] = [];
  for (let round = 0; round < 2; round++) {
    mates.forEach((mate, i) => {
      const names = placed.filter((_, other) => other !== i).map(({ box }) => box);
      const squares = mates.filter((other) => other !== mate).map(squareAt);
      placed[i] = bestSide(mate, names, squares);
    });
  }
  return placed.map(({ side }) => side);
}
