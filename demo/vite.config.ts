import { uiKit } from "@vmigerjo/ui-kit/vite";
import { defineConfig } from "vitest/config";

export default defineConfig({
  plugins: [uiKit()],
  // The route and the drawings of the boards lie outside this folder.
  server: { port: 8792, fs: { allow: [".."] } },
  // Never publish the source: no source maps.
  build: {
    sourcemap: false,
    assetsInlineLimit: 0,
    // The app for a real tracker is the index, and the simulation has a page of its own.
    rolldownOptions: { input: ["index.html", "demo/index.html"] },
  },
  // GitHub is sometimes three times slower than a laptop.
  test: { include: ["tests/**/*.test.ts"], testTimeout: 20_000 },
});
