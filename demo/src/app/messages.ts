import { sosStates, type SosState } from "../shared/teammate.ts";

export const PROTOCOL = 1;

const viewOf = (bytes: Uint8Array): DataView =>
  new DataView(bytes.buffer, bytes.byteOffset, bytes.length);

export interface Hello {
  version: number;
  /** The number of the chip, which no other tracker has. */
  device: string;
}

export function readHello(data: Uint8Array): Hello {
  const view = viewOf(data);
  return { version: view.getUint8(0), device: view.getBigUint64(4, true).toString(16) };
}

/** In degrees. */
export interface Spot {
  latitude: number;
  longitude: number;
}

export interface Member {
  number: number;
  name: string;
  wasHeard: boolean;
  spot: Spot | undefined;
  /** Of the position, in seconds. */
  age: number;
  /** In metres, of the circle around an estimated position. Undefined when GPS gave it. */
  radius: number | undefined;
  sos: SosState;
}

export interface Team {
  /** The number of the connected tracker. */
  own: number;
  /** The name of who confirmed its call for help, if it knows. */
  confirmedBy: string | undefined;
  /** In the order of their numbers, the connected tracker too. */
  members: Member[];
}

const Flag = { Heard: 1, Position: 2, Estimated: 4 } as const;
const MEMBER_BYTES = 21;

/** The reply to question 9 of docs/usb.md. Undefined when the tracker is in no team. */
export function readTeam(data: Uint8Array): Team | undefined {
  const view = viewOf(data);
  const [own, count, confirmedBy] = [0, 1, 2].map((at) => view.getUint8(at));
  if (!own || !count) return undefined;
  const members: Member[] = [];
  let at = 4;
  for (let number = 1; number <= count; number++) {
    const flags = view.getUint8(at);
    const size = view.getUint8(at + MEMBER_BYTES - 1);
    members.push({
      number,
      name: new TextDecoder().decode(
        data.subarray(at + MEMBER_BYTES, at + MEMBER_BYTES + size),
      ),
      wasHeard: (flags & Flag.Heard) !== 0,
      spot:
        flags & Flag.Position
          ? {
              latitude: view.getInt32(at + 10, true) / 1e7,
              longitude: view.getInt32(at + 14, true) / 1e7,
            }
          : undefined,
      age: view.getUint32(at + 6, true),
      radius: flags & Flag.Estimated ? view.getUint16(at + 18, true) : undefined,
      sos: sosStates[view.getUint8(at + 1)] ?? "none",
    });
    at += MEMBER_BYTES + size;
  }
  return { own, confirmedBy: members[(confirmedBy ?? 0) - 1]?.name, members };
}

const MOST_MEMBERS = 9;
const MOST_NAME_BYTES = 12;

/** What is wrong with these names for a team, or undefined when they are fine. */
export function problemWith(names: readonly string[]): string | undefined {
  if (names.length < 2) return "A team has at least two members.";
  if (names.length > MOST_MEMBERS) return `A team has at most ${MOST_MEMBERS} members.`;
  if (new Set(names).size < names.length) return "Two members have the same name.";
  const long = names.find((name) => new TextEncoder().encode(name).length > MOST_NAME_BYTES);
  return long && `${long} is too long. A name has at most ${MOST_NAME_BYTES} letters.`;
}
