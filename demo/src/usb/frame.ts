/** The frames of docs/usb.md, for both the demo and the app. */
export const Ask = {
  Hello: 1,
  Walks: 2,
  Slots: 3,
  BeginRoute: 4,
  RoutePart: 5,
  EndWalk: 6,
  Erase: 7,
  SetUpTeam: 8,
  Team: 9,
} as const;
const REPLY = 0x80;
const REFUSED = 0xff;

type Bytes = Uint8Array | readonly number[];

/** The checksum of zip files. */
export function crc32(bytes: Uint8Array): number {
  let crc = 0xffffffff;
  for (const byte of bytes) {
    crc ^= byte;
    for (let bit = 0; bit < 8; bit++) crc = (crc >>> 1) ^ (crc & 1 ? 0xedb88320 : 0);
  }
  return ~crc >>> 0;
}

/** Whole numbers of 32 bits, lowest byte first. */
export const numbers = (...values: number[]): number[] =>
  values.flatMap((value) => [
    value & 255,
    (value >>> 8) & 255,
    (value >>> 16) & 255,
    value >>> 24,
  ]);

/** Adds the checksum and takes out the zeros (COBS), so that a zero marks the end. */
export function pack(message: Bytes): Uint8Array<ArrayBuffer> {
  const out = [0];
  let block: number[] = [];
  const close = (): void => {
    out.push(block.length + 1, ...block);
    block = [];
  };
  for (const byte of [...message, ...numbers(crc32(Uint8Array.from(message)))]) {
    if (block.length === 254) close();
    if (byte === 0) close();
    else block.push(byte);
  }
  close();
  return Uint8Array.from([...out, 0]);
}

/** The message in a frame without its zeros, or undefined when it is damaged. */
export function unpack(frame: Uint8Array): Uint8Array<ArrayBuffer> | undefined {
  const out: number[] = [];
  for (let at = 0; at < frame.length;) {
    const size = frame[at] ?? 0;
    if (size === 0 || at + size > frame.length) return undefined;
    out.push(...frame.subarray(at + 1, at + size));
    at += size;
    if (size < 255 && at < frame.length) out.push(0);
  }
  const message = Uint8Array.from(out.slice(0, -4));
  const sum = numbers(crc32(message));
  return out.length > 4 && sum.every((byte, i) => byte === out.at(i - 4)) ? message : undefined;
}

export type Reply = { data: Uint8Array } | { refused: number };

/** What a frame answers, or undefined when it is no answer to this question. */
export function replyTo(
  question: number,
  number: number,
  frame: Uint8Array,
): Reply | undefined {
  const message = unpack(frame);
  if (!message || message[1] !== number) return undefined;
  if (message[0] === REFUSED) return { refused: message[2] ?? 0 };
  return message[0] === question + REPLY ? { data: message.subarray(2) } : undefined;
}

/** What makes a tracker part of a team, with its own number first. */
export function setupMessage(own: number, key: Uint8Array, names: readonly string[]): number[] {
  const message = [own, ...key, names.length];
  for (const name of names) {
    const bytes = new TextEncoder().encode(name);
    message.push(bytes.length, ...bytes);
  }
  return message;
}
