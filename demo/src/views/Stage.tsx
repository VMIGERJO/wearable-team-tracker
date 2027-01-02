import { StatusLine } from "@vmigerjo/ui-kit/demo";
import type { ComponentChildren } from "preact";
import { useEffect, useRef } from "preact/hooks";
import wide from "../diagram/team-tracker.svg?raw";
import phone from "../diagram/team-tracker-phone.svg?raw";
import type { Snapshot } from "../sim/walk.ts";
import { needsHelp } from "../shared/teammate.ts";
import { liveTexts } from "./live-texts.ts";
import { message } from "./status.ts";
import type { WalkControl } from "./use-walk.ts";
import { areas, order, type Part, partNames, phoneAreas, type View } from "./views.ts";

const label = "The system. Select a part to open it.";
const withButtons = (svg: string, places: Record<Part, string>): string => {
  const buttons = order.map(
    (part) =>
      `<path class="hit" data-open="${part}" d="${places[part]}" tabindex="0" role="button" aria-label="${partNames[part]}"/>`,
  );
  return svg
    .replace("<svg ", `<svg role="group" aria-label="${label}" `)
    .replace("</svg>", `${buttons.join("")}</svg>`);
};
/** Both are on the page and the style sheet shows one, so a screen reader finds only that one. */
const drawings = {
  __html: `<div class="wide">${withButtons(wide, areas)}</div><div class="phone">${withButtons(phone, phoneAreas)}</div>`,
};

const gpsState = ({ powered, gpsBlocked, jumping }: Snapshot): "ok" | "none" | "jump" => {
  if (gpsBlocked || !powered) return "none";
  return jumping ? "jump" : "ok";
};

const radioState = ({ powered, radioBlocked, team }: Snapshot): "ok" | "none" | "sos" => {
  if (!powered) return "none";
  if (needsHelp(team) || team.mates.some(needsHelp)) return "sos";
  return radioBlocked ? "none" : "ok";
};

const partOf = (target: EventTarget | null): Part | undefined =>
  target instanceof Element
    ? ((target.getAttribute("data-open") as Part | null) ?? undefined)
    : undefined;

function Status({ control }: { control: WalkControl }): ComponentChildren {
  const { state, act, startOver } = control;
  const { title, text, attention } = message(state);
  return (
    <StatusLine title={title} text={text} attention={attention}>
      {!state.powered && (
        <button type="button" onClick={() => act((walk) => walk.switchOn())}>
          Switch it on
        </button>
      )}
      {state.powered && state.full && (
        <button type="button" onClick={startOver}>
          Start over
        </button>
      )}
    </StatusLine>
  );
}

/** The drawing. It stays in view, and a click on a part opens it below. */
export function Stage(props: {
  control: WalkControl;
  view: View;
  open: (view: View) => void;
}): ComponentChildren {
  const { control, view, open } = props;
  const { state } = control;
  const stage = useRef<HTMLDivElement>(null);
  const box = useRef<HTMLDivElement>(null);

  // The chart or map below takes the height that is left.
  useEffect(() => {
    const element = stage.current;
    if (!element) return;
    const size = new ResizeObserver(() =>
      document.documentElement.style.setProperty("--stage", `${element.offsetHeight}px`),
    );
    size.observe(element);
    return () => size.disconnect();
  }, []);

  useEffect(() => {
    for (const [name, text] of Object.entries(liveTexts(state))) {
      for (const element of box.current?.querySelectorAll(`[data-live="${name}"]`) ?? []) {
        element.textContent = text;
      }
    }
  }, [state]);

  // The arrow on the screen of the tracker.
  useEffect(() => {
    for (const arrow of box.current?.querySelectorAll<SVGElement>('[data-name="arrow"]') ??
      []) {
      arrow.style.transform = `rotate(${state.guidance?.arrow ?? 0}deg)`;
      arrow.style.visibility = state.guidance ? "visible" : "hidden";
    }
  }, [state.guidance]);

  useEffect(() => {
    for (const part of box.current?.querySelectorAll(".hit") ?? []) {
      part.setAttribute("aria-pressed", String(part.getAttribute("data-open") === view));
    }
  }, [view]);

  // The parts come from the drawing's own file, so they get their events here.
  useEffect(() => {
    const strip = box.current;
    const choose = (event: Event): void => {
      const part = partOf(event.target);
      if (!part) return;
      event.preventDefault();
      open(part === view ? "overview" : part);
    };
    const press = (event: KeyboardEvent): void => {
      if (event.key === "Enter" || event.key === " ") choose(event);
    };
    strip?.addEventListener("click", choose);
    strip?.addEventListener("keydown", press);
    return () => {
      strip?.removeEventListener("click", choose);
      strip?.removeEventListener("keydown", press);
    };
  }, [view, open]);

  return (
    <div ref={stage} className="stage drawing">
      <div
        ref={box}
        className="strip"
        data-power={state.powered ? "on" : "off"}
        data-gps={gpsState(state)}
        data-radio={radioState(state)}
        data-route={state.guidance?.isOff ? "off" : "on"}
        data-walker={state.doing === "lying" || state.doing === "upright" ? "still" : "moving"}
        dangerouslySetInnerHTML={drawings}
      />
      <Status control={control} />
    </div>
  );
}
