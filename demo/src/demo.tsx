import { Frame, Title } from "@vmigerjo/ui-kit";
import "@vmigerjo/ui-kit/style.css";
import "@vmigerjo/ui-kit/demo.css";
import { type ComponentChild, type ComponentChildren, render } from "preact";
import type { Modules } from "./sim/hardware.ts";
import { App } from "./views/App.tsx";
import "./shared/team.css";
import "./views/demo.css";
import deviceUrl from "./wasm/device.wasm?url";
import hardwareUrl from "./wasm/hardware.wasm?url";

const show = (page: ComponentChild): void =>
  render(page, document.getElementById("app") ?? document.body);

async function loadModules(): Promise<Modules> {
  const [device, hardware] = await Promise.all([
    WebAssembly.compileStreaming(fetch(deviceUrl)),
    WebAssembly.compileStreaming(fetch(hardwareUrl)),
  ]);
  return { device, hardware };
}

const site = "https://jordivanmigerode.be";

function Page({ children }: { children: ComponentChildren }): ComponentChildren {
  return (
    <Frame
      name="Jordi Van Migerode"
      home={`${site}/`}
      links={[
        { href: "/", label: "Tracker app" },
        { href: `${site}/portfolio/`, label: "Portfolio" },
      ]}
      footer={
        <>
          <span>A demonstration with an invented team and walk.</span>
          <span>No cookies and no tracking.</span>
        </>
      }
    >
      {children}
    </Frame>
  );
}

try {
  const modules = await loadModules();
  show(
    <Page>
      <App modules={modules} />
    </Page>,
  );
} catch (error) {
  console.error(error);
  show(
    <Page>
      <Title title="The demo could not start">
        Your browser could not load the simulation. Reload the page, or try a newer browser.
      </Title>
    </Page>,
  );
}
