import { Ask, setupMessage } from "../usb/frame.ts";
import { CableOut, Link, PortTaken } from "./link.ts";
import { readHello, readTeam, type Team } from "./messages.ts";
import { choosePort } from "./serial.ts";

const NOTHING = new Uint8Array();
/** A new position can come every second. This also keeps the tracker from starting a new walk. */
const POLL_MS = 2000;
const CONNECT_MS = 3000;
/** The tracker writes the key and the names to its flash, which has to be erased first. */
const SETUP_WAIT_MS = 5000;

export interface LiveState {
  isConnected: boolean;
  isCableIn: boolean;
  /** Another page or program uses the port. */
  isTaken: boolean;
  /** What the tracker told last. Undefined when it is in no team. */
  team: Team | undefined;
  /** When it told that, in milliseconds of `performance.now()`. */
  toldAt: number;
}
const nothing: LiveState = {
  isConnected: false,
  isCableIn: false,
  isTaken: false,
  team: undefined,
  toldAt: 0,
};

/** A connected tracker, which is asked about its team every two seconds. */
export class Live {
  #link: Link | undefined;
  #timer: ReturnType<typeof setTimeout> | undefined;
  #state = nothing;

  constructor(private readonly onChange: (state: LiveState) => void) {}

  #set(change: Partial<LiveState>): void {
    this.#state = { ...this.#state, ...change };
    this.onChange(this.#state);
  }

  /** Call from a click. */
  async connect(): Promise<void> {
    const findPort = await choosePort();
    if (!findPort) return;
    await this.disconnect();
    const link = new Link(findPort, (isCableIn) => {
      if (this.#link === link) this.#set({ isCableIn });
    });
    this.#link = link;
    try {
      await this.#ask(link, CONNECT_MS);
    } catch (error) {
      await this.disconnect();
      throw error;
    }
    this.#set({ isConnected: true });
    this.#again(link);
  }

  async disconnect(): Promise<void> {
    clearTimeout(this.#timer);
    const link = this.#link;
    this.#link = undefined;
    this.#set(nothing);
    await link?.end();
  }

  async #ask(link: Link, total: number): Promise<void> {
    const team = readTeam(await link.ask(Ask.Team, NOTHING, { total }));
    if (this.#link === link) this.#set({ team, isTaken: false, toldAt: performance.now() });
  }

  #again(link: Link): void {
    this.#timer = setTimeout(() => {
      void this.#ask(link, 0)
        .catch((error: unknown) => {
          // The list goes on getting older, which shows that nothing new comes in.
          if (!(error instanceof CableOut)) console.warn("The tracker", error);
          if (this.#link === link) this.#set({ isTaken: error instanceof PortTaken });
        })
        .finally(() => {
          if (this.#link === link) this.#again(link);
        });
    }, POLL_MS);
  }
}

/** Makes trackers a team, one after another. The key is only in here, until the page is closed. */
export class TeamSetup {
  readonly #key = crypto.getRandomValues(new Uint8Array(32));
  /** The number of the chip for each member that is done. */
  readonly #devices = new Map<number, string>();

  constructor(readonly names: readonly string[]) {}

  isDone(number: number): boolean {
    return this.#devices.has(number);
  }

  /** Call from a click. Returns false if no port was chosen. */
  async setUp(number: number): Promise<boolean> {
    const findPort = await choosePort();
    if (!findPort) return false;
    const link = new Link(findPort, () => {});
    try {
      const { device } = readHello(await link.ask(Ask.Hello, NOTHING, { total: CONNECT_MS }));
      const other = [...this.#devices].find(([n, id]) => id === device && n !== number);
      if (other)
        throw new Error(
          `This tracker was already set up for ${this.names[other[0] - 1]}. Connect another one.`,
        );
      const message = setupMessage(number, this.#key, this.names);
      await link.ask(Ask.SetUpTeam, Uint8Array.from(message), { wait: SETUP_WAIT_MS });
      const team = readTeam(await link.ask(Ask.Team, NOTHING));
      if (team?.own !== number)
        throw new Error("The tracker did not keep the team. Try again.");
      this.#devices.set(number, device);
      return true;
    } finally {
      await link.end();
    }
  }
}
