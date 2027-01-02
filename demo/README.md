# The site

teamtracker.jordivanmigerode.be has two pages. They share the list of teammates and the code for USB messages.

- The index is the tracker app, for a real tracker on a USB cable. It has no simulated data.
- `/demo/` is the live demo. It runs the C++ code of this repository in the browser, on simulated hardware, and everything on its map is invented.

## The tracker app

- `src/app/link.ts` asks the tracker one question at a time over Web Serial, and goes on after a pulled cable. It comes from the routes app.
- `src/app/live.ts` asks for the team every two seconds. It also sets up a team, and the key is gone once the page is closed.
- `src/app/team-map.ts` draws the map with MapLibre. The positions stay in the browser.
- `src/worker/map.ts` gives the background, a Protomaps file of East Flanders that is in the bucket of the routes app. It gives nothing else from that bucket. Outside the province only the team and the scale show.

Nothing has been tried with a real tracker.

## How the demo works

- `cpp/device.cpp` compiles the device code to WebAssembly, a format that browsers can run. It uses the parts list of the T-Beam Supreme.
- `cpp/hardware.cpp` does the same with the simulated walk from `../simulation`, the simulated flash of device-kit, and the radio net with seven teammates. Each teammate runs the team code of the device.
- `src/sim` connects the two. A power cut stops the device code in the middle of a write and throws that instance away, so its memory is really gone. Switching on starts a new instance, which finds only the flash.
- Everything that the page calls "stored" was read back from that flash.
- `src/sim/check.ts` compares the stored track before and after a cut, and counts the seconds that are missing.
- The route is `../simulation/routes/loop.json`, a file from the routes app. It goes to the device once, over the simulated USB cable. After a power cut the device finds it in its flash.
- `src/sim/computer.ts` is the other end of that cable, and speaks the messages of [docs/usb.md](../docs/usb.md).
- On the way back, and after the warning, the simulated walker follows only the arrow that the device code gives.
- `src/diagram` has the two drawings of the portfolio page, one for wide screens and one for phones. The page fills in the `data-live` texts, keeps the drawing in view and uses it as the menu.
- `src/views` is the page, in Preact. The general look comes from the [ui-kit](https://github.com/VMIGERJO/ui-kit) package.

SHA-256 and AES-256-GCM come from the `@noble` libraries. The memory is 64 kB, almost three hours of walking, so a visitor can see it fill.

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

To see the app's map on your own computer, put a map file in the local bucket of Wrangler as `region/1/map.pmtiles`, and `region/manifest.json` with `{"version":1,"box":{}}`. Then run `bun run build` and `bunx wrangler dev`.

## Publishing

GitHub runs the C++ tests and `bun run check` on every push. On `main` it then sends the site to Cloudflare, but only if both pass. Otherwise the old version stays online. The steps are in `.github/workflows/check.yml`. They need a Cloudflare token as the secret `CLOUDFLARE_API_TOKEN`, and the variable `CLOUDFLARE_ACCOUNT_ID`.

## After a milestone

Connect the new part in `cpp` and `src/sim`, show it in the details of its part (`src/views/Details.tsx`), and change its kind in `src/views/Parts.tsx`.
