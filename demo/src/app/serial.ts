import type { Port } from "./link.ts";

interface SerialPort extends Port {
  getInfo(): { usbVendorId?: number; usbProductId?: number };
}
/** The Web Serial API, for which TypeScript has no types. */
interface Serial {
  requestPort(): Promise<SerialPort>;
  /** The ports that this page may use and that are there now. */
  getPorts(): Promise<SerialPort[]>;
}
/** Undefined in browsers that can't use a USB port. */
const serial = (): Serial | undefined => (navigator as { serial?: Serial }).serial;
export const canConnect = (): boolean => serial() !== undefined;

/** Call from a click: the browser then asks which port to use. Undefined if none was chosen. */
export async function choosePort(): Promise<(() => Promise<Port | null>) | undefined> {
  const port = await serial()
    ?.requestPort()
    .catch((error: unknown) => {
      if (error instanceof DOMException && error.name === "NotFoundError") return undefined;
      throw error;
    });
  return port && (() => findAgain(port));
}

/** The browser gives the port back after the cable was out, sometimes as a new object. */
async function findAgain(port: SerialPort): Promise<Port | null> {
  const ports = (await serial()?.getPorts()) ?? [];
  const { usbVendorId, usbProductId } = port.getInfo();
  return (
    ports.find((other) => other === port) ??
    ports.find((other) => {
      const info = other.getInfo();
      return info.usbVendorId === usbVendorId && info.usbProductId === usbProductId;
    }) ??
    null
  );
}
