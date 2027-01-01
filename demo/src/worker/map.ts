import type { R2Bucket, RateLimit } from "@cloudflare/workers-types";

interface Env {
  /** The bucket of the routes app (navigation-wearable, scripts/region.ts fills it). */
  AREAS: Pick<R2Bucket, "get">;
  GUARD: Pick<RateLimit, "limit">;
}

const MANIFEST = "region/manifest.json";
/** More than the largest tile or directory that a map asks for at once. */
const MOST_BYTES = 2 ** 20;

/** Where the background of the map comes from. */
export interface MapInfo {
  /** Time at which it was made. */
  version: number;
  box: { west: number; south: number; east: number; north: number };
}

const refuse = (status: number): Response => new Response(null, { status });

/** One closed range, which is all that the app asks for. */
function readRange(header: string | null): { offset: number; length: number } | undefined {
  const [, first, last] = /^bytes=(\d{1,12})-(\d{1,12})$/.exec(header ?? "") ?? [];
  const [offset, end] = [Number(first), Number(last)];
  const length = end - offset + 1;
  // Written so that NaN fails too.
  return length > 0 && length <= MOST_BYTES ? { offset, length } : undefined;
}

async function info(env: Env): Promise<Response> {
  const object = await env.AREAS.get(MANIFEST);
  if (!object) return refuse(404);
  // Written by our own script. The rest of it is about files that are not public.
  const { version, box }: MapInfo = await object.json();
  const headers = { "Cache-Control": "public, max-age=3600" };
  return Response.json({ version, box } satisfies MapInfo, { headers });
}

async function part(env: Env, version: string, header: string | null): Promise<Response> {
  const range = readRange(header);
  if (!range) return refuse(416);
  const key = `region/${version}/map.pmtiles`;
  // The bucket fails on a range that starts after the end of the file.
  const object = await env.AREAS.get(key, { range }).catch(() => undefined);
  if (object === undefined) return refuse(416);
  if (!object) return refuse(404);
  const length = Math.min(range.length, object.size - range.offset);
  // The Workers and DOM stream types differ on paper only.
  return new Response(object.body as unknown as ReadableStream, {
    status: 206,
    headers: {
      "Content-Type": "application/octet-stream",
      "Content-Length": String(length),
      "Content-Range": `bytes ${range.offset}-${range.offset + length - 1}/${object.size}`,
      // The version is in the address, so what is there never changes.
      "Cache-Control": "public, max-age=31536000, immutable",
    },
  });
}

/** Gives the map of East Flanders to anyone, and nothing else from the bucket. */
export default {
  async fetch(request: Request, env: Env): Promise<Response> {
    if (request.method !== "GET") return refuse(405);
    const key = request.headers.get("CF-Connecting-IP") ?? "";
    if (!(await env.GUARD.limit({ key })).success) return refuse(429);
    const { pathname } = new URL(request.url);
    if (pathname === "/map/info") return info(env);
    const [, version] = /^\/map\/(\d{1,16})$/.exec(pathname) ?? [];
    return version ? part(env, version, request.headers.get("Range")) : refuse(404);
  },
};
