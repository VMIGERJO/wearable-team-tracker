import { useEffect, useState } from "preact/hooks";
import type { Modules } from "../sim/hardware.ts";
import { type Snapshot, Walk, type World } from "../sim/walk.ts";
import { isComingBack } from "./status.ts";

/** Twenty times as fast as a real walk. */
const TICK_MS = 100;
const SECONDS_PER_TICK = 2;
/** Coming back to the route, or waiting for a confirmation, is too short to see at full speed. */
const SLOW_TICK_MS = 200;
/** The screen of the tracker stays on for 30 seconds. This gives a visitor 12 to read it. */
const READING_TICK_MS = 400;
/** Start with some track, so the map is not empty. */
const HEAD_START_SECONDS = 300;

function start(modules: Modules): Walk {
  const walk = new Walk(modules);
  for (let i = 0; i < HEAD_START_SECONDS; i++) walk.second();
  return walk;
}

export interface WalkControl {
  state: Snapshot;
  world: World;
  running: boolean;
  setRunning: (running: boolean) => void;
  act: (action: (walk: Walk) => void) => void;
  startOver: () => void;
}

export function useWalk(modules: Modules): WalkControl {
  const [walk, setWalk] = useState(() => start(modules));
  const [state, setState] = useState(walk.snapshot);
  const [running, setRunning] = useState(true);
  const ticking = running && !state.full;
  const isCalling = state.team.sos === "calling" && !state.radioBlocked;
  const slow = isComingBack(state) || isCalling || state.watching;
  const pace = state.watching ? READING_TICK_MS : slow ? SLOW_TICK_MS : TICK_MS;

  useEffect(() => {
    if (!ticking) return;
    const timer = setInterval(() => {
      for (let i = 0; i < (slow ? 1 : SECONDS_PER_TICK); i++) walk.second();
      setState(walk.snapshot);
    }, pace);
    return () => clearInterval(timer);
  }, [walk, ticking, slow, pace]);

  return {
    state,
    world: walk.world,
    running,
    setRunning,
    act: (action) => {
      action(walk);
      setState(walk.snapshot);
    },
    startOver: () => {
      const fresh = start(modules);
      setWalk(fresh);
      setState(fresh.snapshot);
      setRunning(true);
    },
  };
}
