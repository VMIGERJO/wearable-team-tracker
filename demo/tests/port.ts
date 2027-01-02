import type { Port } from "../src/app/link.ts";
import { Device, Hardware } from "../src/sim/hardware.ts";
import { memberNames } from "../src/sim/team.ts";
import { Ask, pack, setupMessage, unpack } from "../src/usb/frame.ts";
import { modules } from "./modules.ts";

/** The real code of the tracker on simulated hardware, behind a port as the browser gives it. */
export class PluggedTracker {
  readonly hardware = new Hardware(modules, 16, 1);
  readonly device = new Device(modules, this.hardware);
  isIn = true;
  /** The questions that made it part of a team, with the key in them. */
  readonly setups: Uint8Array[] = [];
  #pullers = new Set<() => void>();

  /** `chip` goes in place of the number that is built into the code. */
  constructor(private readonly chip = 1) {}

  joinInventedTeam(): void {
    const key = Uint8Array.from({ length: 32 }, (_, i) => i);
    const setup = setupMessage(1, key, memberNames);
    this.device.overUsb(pack([Ask.SetUpTeam, 1, ...setup]));
    this.hardware.createTeam(Uint8Array.from(setup), 5);
  }
  pass(seconds: number): void {
    for (let i = 0; i < seconds * 20; i++) {
      if (i % 20 === 0) this.hardware.advanceSecond();
      this.hardware.tick();
      this.device.pollRadio();
      if (i % 20 === 19) this.device.second();
    }
  }
  pull(): void {
    this.isIn = false;
    for (const pull of this.#pullers) pull();
    this.#pullers.clear();
  }

  #answer(bytes: Uint8Array): Uint8Array {
    const question = unpack(bytes.subarray(1, -1));
    if (question?.[0] === Ask.SetUpTeam) this.setups.push(question);
    const frame = this.device.overUsb(bytes);
    const message = unpack(frame.subarray(1, -1));
    if (message?.[0] !== 0x80 + Ask.Hello) return frame;
    message[6] = this.chip;
    return pack(message);
  }

  /** Another page has the port open, which the browser does not say. */
  isTaken = false;

  port(): Port & { getInfo(): { usbVendorId: number; usbProductId: number } } {
    let streams: Pick<Port, "readable" | "writable"> = { readable: null, writable: null };
    let pull = (): void => {};
    return {
      get readable() {
        return streams.readable;
      },
      get writable() {
        return streams.writable;
      },
      getInfo: () => ({ usbVendorId: 1, usbProductId: 2 }),
      open: async () => {
        if (!this.isIn || this.isTaken || streams.readable)
          throw new Error("Failed to open the port");
        let out!: ReadableStreamDefaultController<Uint8Array>;
        const readable = new ReadableStream<Uint8Array>({ start: (c) => void (out = c) });
        const writable = new WritableStream<Uint8Array<ArrayBuffer>>({
          write: (bytes) => {
            const reply = this.#answer(bytes);
            // In two parts, because a stream does not keep messages together.
            out.enqueue(reply.slice(0, 5));
            out.enqueue(reply.slice(5));
          },
        });
        pull = () => out.error(new Error("The device has been lost."));
        this.#pullers.add(pull);
        streams = { readable, writable };
      },
      close: async () => {
        if (streams.readable?.locked || streams.writable?.locked)
          throw new Error("The stream is locked");
        this.#pullers.delete(pull);
        streams = { readable: null, writable: null };
      },
    };
  }
}
