import { Ask, pack, replyTo } from "../usb/frame.ts";
import { PROTOCOL, readHello } from "./messages.ts";

const join = (a: Uint8Array, b: Uint8Array): Uint8Array => Uint8Array.from([...a, ...b]);

/** The parts of a port of the Web Serial API that are used here. TypeScript has no types for it. */
export interface Port {
  readonly readable: ReadableStream<Uint8Array> | null;
  readonly writable: WritableStream<Uint8Array<ArrayBuffer>> | null;
  open(options: { baudRate: number }): Promise<void>;
  close(): Promise<void>;
}

/** The tracker did not answer. */
export class CableOut extends Error {
  constructor(message = "The tracker does not answer. Check the cable.") {
    super(message);
  }
}

/** The port is there and does not open. Nearly always another page or program uses it. */
export class PortTaken extends CableOut {
  constructor() {
    super(
      "The tracker is in use. Close other pages that are connected to it, such as the routes app.",
    );
  }
}

/** Of a refusal. */
const Reason = { Unknown: 1, Storage: 2, NoTeam: 7 } as const;
const reasons: Record<number, string> = {
  [Reason.Unknown]: "The tracker does not know this message. It may need newer firmware.",
  [Reason.Storage]: "The memory of the tracker reports an error.",
  [Reason.NoTeam]: "The tracker did not accept this team.",
};
/** The tracker said no. */
export class Refused extends Error {
  constructor(reason: number) {
    super(reasons[reason] ?? `The tracker refused (${reason}).`);
  }
}

/** Another tracker, or one that this app can't talk to. */
export class WrongTracker extends Error {}

interface Patience {
  /** Milliseconds for one reply. */
  wait: number;
  /** Milliseconds to keep asking while the cable is out. */
  total: number;
}
const PAUSE_MS = 200;
/** A longer frame can only be noise. The tracker sends at most 1100 bytes. */
const LONGEST = 2000;

interface Question {
  code: number;
  number: number;
  answer: (data: Uint8Array) => void;
  fail: (error: Error) => void;
}

/**
 * Asks the tracker one question at a time. Every question can be asked twice, so after a pulled
 * cable it opens the port again and repeats the last one.
 */
export class Link {
  private port: Port | null = null;
  /** Number of the tracker. Another one can be at the end of the cable after it was out. */
  private device: string | null = null;
  private reader: ReadableStreamDefaultReader<Uint8Array> | null = null;
  private question: Question | null = null;
  private number = 0;
  private last: Promise<unknown> = Promise.resolve();
  private ended = false;

  constructor(
    /** Null while the cable is out. */
    private readonly findPort: () => Promise<Port | null>,
    private readonly onChange: (isOpen: boolean) => void,
    private readonly patience: Patience = { wait: 1000, total: 30_000 },
  ) {}

  ask(code: number, data: Uint8Array, patience: Partial<Patience> = {}): Promise<Uint8Array> {
    const turn = this.last.then(() => this.keepAsking(code, data, patience));
    this.last = turn.catch(() => null);
    return turn;
  }

  /** For good. Waits until the port is free for other programs. */
  async end(): Promise<void> {
    this.ended = true;
    await this.close();
  }

  private async keepAsking(
    code: number,
    data: Uint8Array,
    patience: Partial<Patience>,
  ): Promise<Uint8Array> {
    const { wait, total } = { ...this.patience, ...patience };
    const giveUp = performance.now() + total;
    while (true) {
      try {
        return await this.askOnce(code, data, wait);
      } catch (error) {
        if (error instanceof Refused) throw error;
        await this.close();
        if (error instanceof WrongTracker) throw error;
        if (this.ended || performance.now() >= giveUp)
          throw error instanceof PortTaken ? error : new CableOut();
        await new Promise((done) => setTimeout(done, PAUSE_MS));
      }
    }
  }

  private async askOnce(code: number, data: Uint8Array, wait: number): Promise<Uint8Array> {
    let { port } = this;
    if (!port) {
      port = await this.open();
      this.meet(await this.exchange(port, Ask.Hello, new Uint8Array(), wait));
      this.onChange(true);
    }
    return this.exchange(port, code, data, wait);
  }

  private meet(reply: Uint8Array): void {
    const { version, device } = readHello(reply);
    if (version !== PROTOCOL)
      throw new WrongTracker("The tracker speaks another version than this app.");
    this.device ??= device;
    if (this.device !== device)
      throw new WrongTracker("This is another tracker. Disconnect first, and then connect it.");
  }

  private async exchange(
    port: Port,
    code: number,
    data: Uint8Array,
    wait: number,
  ): Promise<Uint8Array> {
    this.number = (this.number + 1) % 256;
    const { number } = this;
    let timer: ReturnType<typeof setTimeout> | undefined;
    const reply = new Promise<Uint8Array>((answer, fail) => {
      this.question = { code, number, answer, fail };
      timer = setTimeout(() => fail(new CableOut()), wait);
    });
    const writer = port.writable?.getWriter();
    try {
      if (!writer) throw new CableOut();
      // A write into a dead port can hang. The reply has a time limit, so that one decides.
      await Promise.race([writer.write(pack([code, number, ...data])), reply]);
      return await reply;
    } finally {
      writer?.releaseLock();
      clearTimeout(timer);
      this.question = null;
    }
  }

  private async open(): Promise<Port> {
    const port = this.ended ? null : await this.findPort();
    if (!port) throw new CableOut();
    await port.open({ baudRate: 115_200 }).catch(() => {
      throw new PortTaken();
    });
    this.port = port;
    void this.listen(port);
    return port;
  }

  private async close(): Promise<void> {
    const { port, reader } = this;
    if (!port) return;
    this.port = null;
    this.reader = null;
    this.onChange(false);
    // A port that is gone already can't be closed in order.
    await reader?.cancel().catch(() => null);
    reader?.releaseLock();
    await port.writable?.abort().catch(() => null);
    await port.close().catch(() => null);
  }

  private async listen(port: Port): Promise<void> {
    const reader = port.readable?.getReader();
    if (!reader) return;
    this.reader = reader;
    let received: Uint8Array = new Uint8Array();
    try {
      for (let part = await reader.read(); !part.done; part = await reader.read()) {
        received = this.takeFrames(join(received, part.value));
      }
    } catch {
      // The cable was pulled, which the question hears below.
    }
    this.question?.fail(new CableOut());
    if (this.port === port) await this.close();
  }

  /** Returns what is left behind the last whole frame. */
  private takeFrames(received: Uint8Array): Uint8Array {
    let from = 0;
    for (let end = received.indexOf(0); end !== -1; end = received.indexOf(0, from)) {
      this.hear(received.subarray(from, end));
      from = end + 1;
    }
    const rest = received.slice(from);
    return rest.length > LONGEST ? new Uint8Array() : rest;
  }

  private hear(frame: Uint8Array): void {
    const { question } = this;
    const reply = question && replyTo(question.code, question.number, frame);
    if (!reply) return;
    if ("refused" in reply) question.fail(new Refused(reply.refused));
    else question.answer(reply.data);
  }
}
