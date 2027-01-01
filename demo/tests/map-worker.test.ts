import { expect, test } from "vitest";
import worker from "../src/worker/map.ts";

const MAP = Uint8Array.from({ length: 1000 }, (_, i) => i % 251);
const files: Record<string, Uint8Array | object> = {
  "region/manifest.json": {
    version: 7,
    previous: 6,
    box: { west: 1 },
    name: "x",
    pathBytes: 3,
  },
  "region/7/map.pmtiles": MAP,
  "region/7/paths.bin": MAP,
};
const asked: string[] = [];
let isAllowed = true;
type Environment = Parameters<typeof worker.fetch>[1];

// The parts of the bucket that the worker uses.
const env = {
  AREAS: {
    get: async (key: string, options?: { range: { offset: number; length: number } }) => {
      asked.push(key);
      const file = files[key];
      if (!file) return null;
      if (!(file instanceof Uint8Array)) return { json: async () => file };
      const { offset, length } = options!.range;
      if (offset >= file.length) throw new Error("The requested range is not satisfiable");
      return {
        size: file.length,
        body: new Blob([file.slice(offset, offset + length)]).stream(),
      };
    },
  },
  GUARD: { limit: async () => ({ success: isAllowed }) },
} as unknown as Environment;

const get = (path: string, range?: string): Promise<Response> =>
  worker.fetch(
    new Request(`https://example.org${path}`, { headers: range ? { Range: range } : {} }),
    env,
  );

test("gives parts of the map to anyone", async () => {
  const reply = await get("/map/7?from=10", "bytes=10-19");
  expect(reply.status).toBe(206);
  expect(reply.headers.get("Content-Range")).toBe("bytes 10-19/1000");
  expect(new Uint8Array(await reply.arrayBuffer())).toEqual(MAP.slice(10, 20));
  const end = await get("/map/7", "bytes=990-2000");
  expect(end.headers.get("Content-Range")).toBe("bytes 990-999/1000");
  expect(end.headers.get("Content-Length")).toBe("10");
});

test("tells the version and the box, and nothing about the other files", async () => {
  expect(await (await get("/map/info")).json()).toEqual({ version: 7, box: { west: 1 } });
});

test("refuses everything else in the bucket, the whole file, and bad ranges", async () => {
  asked.length = 0;
  for (const path of [
    "/map/7/paths",
    "/map/",
    "/map/../region/7/paths.bin",
    "/map/x",
    "/map/-1",
  ])
    expect((await get(path, "bytes=0-9")).status).toBe(404);
  for (const range of [undefined, "bytes=0-", "bytes=9-3", "bytes=0-1048576", "bytes=0-1,3-4"])
    expect((await get("/map/7", range)).status).toBe(416);
  expect(asked).toEqual([]);
  expect((await get("/map/7", "bytes=5000-5009")).status).toBe(416);
  expect((await get("/map/8", "bytes=0-9")).status).toBe(404);
});

test("refuses too many requests, and anything but reading", async () => {
  isAllowed = false;
  expect((await get("/map/info")).status).toBe(429);
  isAllowed = true;
  const post = new Request("https://example.org/map/info", { method: "POST" });
  expect((await worker.fetch(post, env)).status).toBe(405);
});
