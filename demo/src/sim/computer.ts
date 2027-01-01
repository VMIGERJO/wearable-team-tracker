/**
 * The computer at the other end of the USB cable, as docs/usb.md describes it. The routes app does
 * the same over a real port.
 */
const code = {
  walks: 2,
  slots: 3,
  beginRoute: 4,
  routePart: 5,
  endWalk: 6,
  erase: 7,
  setUpTeam: 8,
  hello: 1,
};
const REPLY = 0x80;
const WALK_BYTES = 20;
const SLOT_BYTES = 32;
const ROUTE_PART = 1000;
/** A copy takes about this many seconds of the walk, so that there is time to pull the cable. */
const COPY_SECONDS = 80;

/** The checksum of zip files. */
export function crc32(bytes: Uint8Array): number {
  let crc = 0xffffffff;
  for (const byte of bytes) {
    crc ^= byte;
    for (let bit = 0; bit < 8; bit++) crc = (crc >>> 1) ^ (crc & 1 ? 0xedb88320 : 0);
  }
  return ~crc >>> 0;
}

const numbers = (...values: number[]): number[] =>
  values.flatMap((value) => [
    value & 255,
    (value >>> 8) & 255,
    (value >>> 16) & 255,
    value >>> 24,
  ]);

/** Adds the checksum and takes out the zeros (COBS), so that a zero marks the end. */
export function pack(message: readonly number[]): Uint8Array {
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

/** The message in a frame, or undefined when it is damaged. */
export function unpack(frame: Uint8Array): Uint8Array | undefined {
  const bytes = frame.filter((_, i) => i > 0 && i < frame.length - 1);
  const out: number[] = [];
  for (let at = 0; at < bytes.length;) {
    const size = bytes[at] ?? 0;
    if (size === 0 || at + size > bytes.length) return undefined;
    out.push(...bytes.subarray(at + 1, at + size));
    at += size;
    if (size < 255 && at < bytes.length) out.push(0);
  }
  const message = Uint8Array.from(out.slice(0, -4));
  const sum = numbers(crc32(message));
  return out.length > 4 && sum.every((byte, i) => byte === out.at(i - 4)) ? message : undefined;
}

export interface CopiedWalk {
  number: number;
  /** Ten seconds or less in each. */
  slots: number;
  received: number;
}

interface Copy extends CopiedWalk {
  next: number;
  end: number;
}

/** Sends bytes to the device and returns its answer. */
export type Cable = (bytes: Uint8Array) => Uint8Array;

export class Computer {
  #number = 0;
  #copies: Copy[] = [];
  #copying = false;
  /** Undefined while the cable is out. */
  #cable: Cable | undefined;

  plugIn(cable: Cable): void {
    this.#cable = cable;
  }
  pull(): void {
    this.#cable = undefined;
  }
  get isConnected(): boolean {
    return this.#cable !== undefined;
  }
  get walks(): CopiedWalk[] {
    return this.#copies.map(({ number, slots, received }) => ({ number, slots, received }));
  }
  get isCopying(): boolean {
    return this.#copying;
  }

  #ask(question: number, data: readonly number[] = []): DataView {
    if (!this.#cable) throw new Error("The cable is out");
    this.#number = (this.#number + 1) % 256;
    const reply = unpack(this.#cable(pack([question, this.#number, ...data])));
    if (!reply || reply[0] !== question + REPLY) {
      throw new Error(`The tracker refused message ${question}, reason ${reply?.[2]}`);
    }
    return new DataView(reply.buffer, 2);
  }

  sendRoute(text: string): void {
    const bytes = new TextEncoder().encode(text);
    let at = this.#ask(code.beginRoute, numbers(bytes.length, crc32(bytes))).getUint32(0, true);
    while (at < bytes.length) {
      const part = bytes.subarray(at, at + ROUTE_PART);
      at = this.#ask(code.routePart, [...numbers(at), ...part]).getUint32(0, true);
    }
  }

  /** What the device gets to become a member of a team, with its own number first. */
  setUpTeam(own: number, key: Uint8Array, names: readonly string[]): Uint8Array {
    const message = [own, ...key, names.length];
    for (const name of names) {
      const bytes = new TextEncoder().encode(name);
      message.push(bytes.length, ...bytes);
    }
    this.#ask(code.setUpTeam, message);
    return Uint8Array.from(message);
  }

  /** Size of the route that the device keeps in flash. */
  get routeBytes(): number {
    return this.#ask(code.hello).getUint32(20, true);
  }

  /** Ends the walk and starts to copy it. */
  beginCopy(): void {
    const hello = this.#ask(code.hello);
    if (hello.getUint8(1)) this.#ask(code.endWalk, numbers(hello.getUint16(2, true)));
    const list = this.#ask(code.walks, numbers(0));
    for (let at = 4; at < list.byteLength; at += WALK_BYTES) {
      const number = list.getUint16(at, true);
      const [next, end, slots] = [4, 8, 16].map((field) => list.getUint32(at + field, true));
      if (next === undefined || end === undefined || slots === undefined) return;
      if (this.#copies.some((copy) => copy.number === number)) continue;
      this.#copies.push({ number, next, end, slots, received: 0 });
    }
    this.#copying = true;
  }

  /** One second of the exchange. After a pulled cable it goes on with the next slot. */
  second(): void {
    if (!this.#cable) return;
    const copy = this.#copies.find(({ next, end }) => next < end);
    if (!this.#copying || !copy) {
      this.#copying = false;
      // The device starts a new walk when nobody is there.
      this.#ask(code.hello);
      return;
    }
    const many = Math.ceil(copy.slots / COPY_SECONDS);
    const to = Math.min(copy.end, copy.next + many);
    const reply = this.#ask(code.slots, numbers(copy.next, to));
    copy.next = reply.getUint32(0, true);
    copy.received += (reply.byteLength - 4) / SLOT_BYTES;
  }

  /** Everything that the device holds is here, and it records nothing now. */
  get canErase(): boolean {
    if (!this.#cable || this.#copies.length === 0) return false;
    const hello = this.#ask(code.hello);
    const last = this.#copies.at(-1);
    return (
      hello.getUint8(1) === 0 &&
      hello.getUint32(12, true) > 0 &&
      last?.number === hello.getUint16(2, true) &&
      this.#copies.every(({ received, slots }) => received === slots)
    );
  }
  erase(): void {
    const hello = this.#ask(code.hello);
    const [used, last] = [hello.getUint32(12, true), hello.getUint16(2, true)];
    this.#ask(code.erase, numbers(used, last));
  }
}
