import { gcm } from "@noble/ciphers/aes.js";
import { sha256 } from "@noble/hashes/sha2.js";

const KEY_BYTES = 32;
const NONCE_BYTES = 12;

type AesArguments = [
  isOpening: number,
  key: number,
  nonce: number,
  extra: number,
  extraSize: number,
  address: number,
  size: number,
  out: number,
];

/** The encryption and the hash that cpp/crypto.hpp asks for. A board has its own library. */
export function cryptoFor(memory: () => WebAssembly.Memory): WebAssembly.ModuleImports {
  const copy = (address: number, size: number): Uint8Array =>
    new Uint8Array(memory().buffer, address, size).slice();
  const write = (address: number, bytes: Uint8Array): void =>
    new Uint8Array(memory().buffer, address, bytes.length).set(bytes);
  return {
    sha256: (address: number, size: number, out: number) => {
      write(out, sha256(copy(address, size)));
      return 1;
    },
    aes_gcm: (...numbers: AesArguments) => {
      const [isOpening, key, nonce, extra, extraSize, address, size, out] = numbers;
      const cipher = gcm(
        copy(key, KEY_BYTES),
        copy(nonce, NONCE_BYTES),
        copy(extra, extraSize),
      );
      const message = copy(address, size);
      try {
        write(out, isOpening ? cipher.decrypt(message) : cipher.encrypt(message));
        return 1;
      } catch {
        return 0; // the tag is wrong, so nobody with the key made this
      }
    },
  };
}
