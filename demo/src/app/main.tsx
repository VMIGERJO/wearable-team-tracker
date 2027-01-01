import { Frame } from "@vmigerjo/ui-kit";
import "@vmigerjo/ui-kit/style.css";
import "@vmigerjo/ui-kit/app.css";
import { render } from "preact";
import "../shared/team.css";
import { order } from "../views/views.ts";
import { App } from "./App.tsx";
import "./app.css";

// The demo used to be at this address, with a part of its drawing behind the #.
if (order.some((part) => `#${part}` === location.hash)) {
  location.replace(`/demo/${location.hash}`);
}

const site = "https://jordivanmigerode.be";

render(
  <Frame
    name="Jordi Van Migerode"
    home={`${site}/`}
    links={[
      { href: "/demo/", label: "Demo" },
      { href: `${site}/portfolio/`, label: "Portfolio" },
    ]}
    footer={
      <>
        <span>The positions of your team stay in this browser.</span>
        <span>No cookies and no tracking.</span>
      </>
    }
  >
    <App />
  </Frame>,
  document.getElementById("app") ?? document.body,
);
