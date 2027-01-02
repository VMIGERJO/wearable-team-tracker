import type { ComponentChildren } from "preact";
import { useEffect, useRef } from "preact/hooks";
import { SCREEN_HEIGHT, SCREEN_WIDTH, type ScreenPicture } from "../sim/types.ts";
import type { WalkControl } from "./use-walk.ts";

const LIT = [226, 238, 255, 255] as const;
const DARK = [8, 11, 16, 255] as const;

/** Four numbers for each dot, as a canvas wants them. */
export function pixelsOf(screen: ScreenPicture | undefined): Uint8ClampedArray<ArrayBuffer> {
  const pixels = new Uint8ClampedArray(SCREEN_WIDTH * SCREEN_HEIGHT * 4);
  for (let dot = 0; dot < SCREEN_WIDTH * SCREEN_HEIGHT; dot++) {
    const isLit = screen?.isOn && ((screen.dots[dot >> 3] ?? 0) >> (dot & 7)) & 1;
    pixels.set(isLit ? LIT : DARK, dot * 4);
  }
  return pixels;
}

const stateOf = (screen: ScreenPicture | undefined): string => {
  if (!screen) return "No power.";
  return screen.isOn
    ? "The screen goes dark 30 seconds after the last press."
    : "The screen is dark to save the battery. A press or a warning lights it.";
};

/** The screen and the select button of the tracker. The device code draws every dot. */
export function TrackerScreen({ control }: { control: WalkControl }): ComponentChildren {
  const { state, act } = control;
  const { screen, powered, full } = state;
  const canvas = useRef<HTMLCanvasElement>(null);

  useEffect(() => {
    const pixels = new ImageData(pixelsOf(screen), SCREEN_WIDTH, SCREEN_HEIGHT);
    canvas.current?.getContext("2d")?.putImageData(pixels, 0, 0);
  }, [screen]);

  return (
    <div className="tracker-screen">
      <canvas ref={canvas} width={SCREEN_WIDTH} height={SCREEN_HEIGHT}>
        {screen?.isOn ? "The screen of the tracker" : "The screen, which is dark"}
      </canvas>
      <div className="stack">
        <div className="row">
          <button
            type="button"
            disabled={!powered || full}
            onClick={() => act((walk) => walk.pressSelect(false))}
          >
            Press
          </button>
          <button
            type="button"
            disabled={!powered || full}
            onClick={() => act((walk) => walk.pressSelect(true))}
          >
            Hold
          </button>
        </div>
        <p className="muted small">{stateOf(screen)}</p>
      </div>
    </div>
  );
}
