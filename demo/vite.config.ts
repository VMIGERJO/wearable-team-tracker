import { uiKit } from "@vmigerjo/ui-kit/vite";
import { defineConfig } from "vitest/config";

export default defineConfig({
  plugins: [uiKit()],
  // The route and the drawings of the boards lie outside this folder.
  server: { port: 8792, fs: { allow: [".."] } },
  // Never publish the source: no source maps.
  build: { sourcemap: false, assetsInlineLimit: 0 },
  // GitHub is sometimes three times slower than a laptop.
  test: { include: ["tests/**/*.test.ts"], testTimeout: 20_000 },
});
