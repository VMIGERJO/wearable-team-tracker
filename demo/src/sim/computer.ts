import { Ask, crc32, numbers, pack, replyTo, setupMessage } from "../usb/frame.ts";

/**
 * The computer at the other end of the USB cable, as docs/usb.md describes it. The routes app and
 * the tracker app do the same over a real port.
 */
const WALK_BYTES = 20;
const SLOT_BYTES = 32;
const ROUTE_PART = 1000;
/** A copy takes about this many seconds of the walk, so that there is time to pull the cable. */
const COPY_SECONDS = 80;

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
    const frame = this.#cable(pack([question, this.#number, ...data]));
    const reply = replyTo(question, this.#number, frame.subarray(1, -1));
    if (!reply || "refused" in reply) {
      throw new Error(`The tracker refused message ${question}, reason ${reply?.refused}`);
    }
    return new DataView(reply.data.buffer, reply.data.byteOffset);
  }

  sendRoute(text: string): void {
    const bytes = new TextEncoder().encode(text);
    let at = this.#ask(Ask.BeginRoute, numbers(bytes.length, crc32(bytes))).getUint32(0, true);
    while (at < bytes.length) {
      const part = bytes.subarray(at, at + ROUTE_PART);
      at = this.#ask(Ask.RoutePart, [...numbers(at), ...part]).getUint32(0, true);
    }
  }

  /** What the device gets to become a member of a team, with its own number first. */
  setUpTeam(own: number, key: Uint8Array, names: readonly string[]): Uint8Array {
    const message = setupMessage(own, key, names);
    this.#ask(Ask.SetUpTeam, message);
    return Uint8Array.from(message);
  }

  /** Size of the route that the device keeps in flash. */
  get routeBytes(): number {
    return this.#ask(Ask.Hello).getUint32(20, true);
  }

  /** Ends the walk and starts to copy it. */
  beginCopy(): void {
    const hello = this.#ask(Ask.Hello);
    if (hello.getUint8(1)) this.#ask(Ask.EndWalk, numbers(hello.getUint16(2, true)));
    const list = this.#ask(Ask.Walks, numbers(0));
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
      this.#ask(Ask.Hello);
      return;
    }
    const many = Math.ceil(copy.slots / COPY_SECONDS);
    const to = Math.min(copy.end, copy.next + many);
    const reply = this.#ask(Ask.Slots, numbers(copy.next, to));
    copy.next = reply.getUint32(0, true);
    copy.received += (reply.byteLength - 4) / SLOT_BYTES;
  }

  /** Everything that the device holds is here, and it records nothing now. */
  get canErase(): boolean {
    if (!this.#cable || this.#copies.length === 0) return false;
    const hello = this.#ask(Ask.Hello);
    const last = this.#copies.at(-1);
    return (
      hello.getUint8(1) === 0 &&
      hello.getUint32(12, true) > 0 &&
      last?.number === hello.getUint16(2, true) &&
      this.#copies.every(({ received, slots }) => received === slots)
    );
  }
  erase(): void {
    const hello = this.#ask(Ask.Hello);
    const [used, last] = [hello.getUint32(12, true), hello.getUint16(2, true)];
    this.#ask(Ask.Erase, numbers(used, last));
  }
}
