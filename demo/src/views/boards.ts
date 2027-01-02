export interface Board {
  /** The folder in boards/. */
  folder: string;
  name: string;
  /** In the order of the list in board.hpp: GPS, motion sensor, compass, screen, SOS button, USB. */
  parts: readonly [boolean, boolean, boolean, boolean, boolean, boolean];
  records: string;
  guides: string;
  withoutGps: string;
  activity: string;
}

export const partRows = ["GPS", "Motion sensor", "Compass", "Screen"] as const;

/** A test compares the parts with the C++ code. */
export const boards: readonly Board[] = [
  {
    folder: "t_beam_supreme",
    name: "T-Beam Supreme",
    parts: [true, true, true, true, true, true],
    records: "Yes",
    guides: "Yes, the arrow always works",
    withoutGps: "Estimates its position",
    activity: "Yes",
  },
  {
    folder: "t_echo_lite",
    name: "T-Echo Lite",
    parts: [true, false, false, true, true, true],
    records: "Yes",
    guides: "Yes, with an arrow while walking",
    withoutGps: "Shows the last position",
    activity: "No",
  },
  {
    folder: "xiao_lora",
    name: "XIAO LoRa board",
    parts: [false, false, false, false, false, true],
    records: "No, radio only",
    guides: "No",
    withoutGps: "Stays in one place",
    activity: "No",
  },
];
