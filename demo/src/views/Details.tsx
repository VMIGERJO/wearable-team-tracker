import { Folded } from "@vmigerjo/ui-kit";
import type { ComponentChildren } from "preact";
import type { Modules } from "../sim/hardware.ts";
import { ActivityPanel } from "./Activity.tsx";
import { Boards } from "./Boards.tsx";
import { Exchange } from "./Exchange.tsx";
import { Gps } from "./Gps.tsx";
import { Guide } from "./Guide.tsx";
import { HundredCuts } from "./HundredCuts.tsx";
import { Layout, Memory } from "./Memory.tsx";
import { Motion } from "./Motion.tsx";
import { RadioSettings, Team, TeamMessage } from "./Team.tsx";
import { type ThingName, Try } from "./Try.tsx";
import type { WalkControl } from "./use-walk.ts";
import type { Part } from "./views.ts";
import { TeamMap, WalkMap } from "./WalkMap.tsx";
import { WithoutGps } from "./WithoutGps.tsx";

/** The things to try, next to the map that they change. */
function WithMap(props: {
  control: WalkControl;
  things: readonly ThingName[];
}): ComponentChildren {
  const { control, things } = props;
  return (
    <div className="beside">
      <Try control={control} things={things} />
      <WalkMap state={control.state} world={control.world} />
    </div>
  );
}

/** What opens below the drawing for each part. */
export function Details({
  view,
  control,
  modules,
}: {
  view: Part;
  control: WalkControl;
  modules: Modules;
}): ComponentChildren {
  const { state, world } = control;
  switch (view) {
    case "gps":
      return (
        <>
          <div className="beside">
            <Try control={control} things={["gps", "jump"]} />
            <WalkMap state={state} world={world} close />
          </div>
          <Gps state={state} />
        </>
      );
    case "motion":
      return (
        <>
          <WithMap control={control} things={["run", "lie", "stand", "gps"]} />
          <ActivityPanel state={state} />
          <WithoutGps state={state} />
          <Motion state={state} />
        </>
      );
    case "tracker":
      return (
        <>
          <WithMap control={control} things={["wrong-turn", "back", "save", "straight"]} />
          <Guide control={control} />
          <Folded title="The same program on several boards">
            <Boards />
          </Folded>
        </>
      );
    case "track":
      return (
        <>
          <Memory state={state} />
          <HundredCuts modules={modules} />
          <Folded title="What is in a square">
            <Layout />
          </Folded>
        </>
      );
    case "routes":
      return (
        <>
          <WithMap control={control} things={["cable", "copy", "erase", "power"]} />
          <Exchange state={state} />
        </>
      );
    case "team":
      return (
        <>
          <div className="beside">
            <Try control={control} things={["mate-sos", "weak", "share", "radio"]} />
            <TeamMap state={state} world={world} />
          </div>
          <Team state={state} />
          <Folded title="The radio settings">
            <RadioSettings state={state} />
          </Folded>
          <Folded title="What is in a message">
            <TeamMessage />
            <Try control={control} things={["repeat"]} />
          </Folded>
        </>
      );
  }
}
