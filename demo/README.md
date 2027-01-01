# Live demo

The page at teamtracker.jordivanmigerode.be. It runs the C++ code of this repository in the browser, on simulated hardware. Everything on the map is invented.

## How it works

- `cpp/device.cpp` compiles the device code to WebAssembly, a format that browsers can run. It uses the parts list of the T-Beam Supreme.
- `cpp/hardware.cpp` does the same with the simulated walk from `../simulation` and the simulated flash of device-kit.
- `src/sim` connects the two. A power cut stops the device code in the middle of a write and throws that instance away, so its memory is really gone. Switching on starts a new instance, which finds only the flash.
- Everything that the page calls "stored" was read back from that flash.
- `src/sim/check.ts` compares the stored track before and after a cut, and counts the seconds that are missing.
- The route is `../simulation/routes/loop.json`, a file from the routes app. It goes to the device once, over the simulated USB cable. After a power cut the device finds it in its flash.
- `src/sim/computer.ts` is the other end of that cable, and speaks the messages of [docs/usb.md](../docs/usb.md).
- On the way back, and after the warning, the simulated walker follows only the arrow that the device code gives.
- `src/diagram` has the two drawings of the portfolio page, one for wide screens and one for phones. The page fills in the `data-live` texts, keeps the drawing in view and uses it as the menu.
- `src/views` is the page, in Preact. The general look comes from the [ui-kit](https://github.com/VMIGERJO/ui-kit) package.

SHA-256 comes from the `@noble/hashes` library. The memory is 64 kB, almost three hours of walking, so a visitor can see it fill.

## Commands

| Command         | What it does                                                                  |
| --------------- | ----------------------------------------------------------------------------- |
| `bun install`   | Install packages                                                              |
| `bun run wasm`  | Compile the C++ code. Installs Emscripten (about 1.5 GB) if `em++` is missing |
| `bun run dev`   | Page with live reload                                                         |
| `bun run check` | Format, lint, types, tests and build                                          |

To avoid installing Emscripten, download the compiled files from the latest run on GitHub:

```bash
gh run download --name wasm --dir demo/src/wasm
```

## Publishing

Cloudflare builds every push to `main` and publishes it only if the C++ tests and `bun run check` pass. Otherwise the old version stays online.

## After a milestone

Connect the new part in `cpp` and `src/sim`, show it in the details of its part (`src/views/Details.tsx`), take it off the `planned` list in `src/views/views.ts`, and change its kind in `src/views/Parts.tsx`.
