import type { Teammate } from "../shared/teammate.ts";
import type { Member, Spot, Team } from "./messages.ts";

const METRES_PER_DEGREE = 111_195;
const radians = (degrees: number): number => (degrees * Math.PI) / 180;

/** Metres to the east and north. Good enough for the few kilometres that the radio reaches. */
export function offset(from: Spot, to: Spot): { east: number; north: number } {
  const middle = (from.latitude + to.latitude) / 2;
  const turned = ((to.longitude - from.longitude + 540) % 360) - 180;
  return {
    east: turned * METRES_PER_DEGREE * Math.cos(radians(middle)),
    north: (to.latitude - from.latitude) * METRES_PER_DEGREE,
  };
}

/** One member as the connected tracker sees it. `passed` is how long ago it told, in seconds. */
function seenFrom(own: Spot | undefined, member: Member, passed: number): Teammate {
  const { spot, age, ...rest } = member;
  const to = own && spot && offset(own, spot);
  return {
    ...rest,
    hasPlace: spot !== undefined,
    age: age + passed,
    distance: to && Math.hypot(to.east, to.north),
    direction: to ? ((Math.atan2(to.east, to.north) * 180) / Math.PI + 360) % 360 : 0,
  };
}

export const ownOf = ({ members, own }: Team): Member | undefined => members[own - 1];

export function othersOf(team: Team, passed: number): Teammate[] {
  const spot = ownOf(team)?.spot;
  return team.members
    .filter(({ number }) => number !== team.own)
    .map((member) => seenFrom(spot, member, passed));
}
