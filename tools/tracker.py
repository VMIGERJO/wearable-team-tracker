#!/usr/bin/env python3
"""Sends a route to the team tracker, copies its walks, and sets up a team, over USB (TT-13, TT-01).

For browsers that can't use a serial port. Reads and writes GPX, the usual file for tracks.
docs/usb.md describes the messages. Needs Python 3.9 or later and pyserial.
"""

from __future__ import annotations

import argparse
import csv
import hashlib
import io
import json
import math
import secrets
import struct
import sys
import time
import xml.etree.ElementTree as ET
import zlib
from dataclasses import dataclass, field
from datetime import datetime, timezone
from pathlib import Path
from typing import Callable, Optional, Protocol

VERSION = 1
HELLO, WALKS, SLOTS, BEGIN_ROUTE, ROUTE_PART, END_WALK, ERASE_WALKS, SET_UP_TEAM, TEAM = range(1, 10)
REPLY, REFUSED = 0x80, 0xFF
CHANGED, DAMAGED = 3, 5
REFUSALS = {
    1: "The tracker does not know this message. It may need newer firmware.",
    2: "The memory of the tracker reports an error.",
    CHANGED: "The tracker recorded something new in the meantime. Nothing was erased.",
    4: "The route is too long for the tracker.",
    DAMAGED: "The route arrived damaged.",
    6: "The tracker can't read this route. It keeps the one it had.",
    7: "The tracker can't read this team. It keeps the one it had.",
}
MOST_MEMBERS = 9
MOST_NAME_BYTES = 12
SLOT = 32
ROUTE_PART_SIZE = 1000
MOST_POINTS = 800
METRES_PER_DEGREE = 111_195.1
# The table in core/include/team_tracker/team_radio.hpp: megahertz and spreading factor.
RADIO_SETTINGS = ((868.3, 9), (869.525, 9), (869.525, 10), (869.525, 7))


class TrackerError(Exception):
    """Something the user should read."""


class Refused(TrackerError):
    def __init__(self, code: int) -> None:
        super().__init__(REFUSALS.get(code, f"The tracker refused (code {code})."))
        self.code = code


class CableOut(TrackerError):
    """No answer."""


# --- Frames -------------------------------------------------------------------------------------


def pack(message: bytes) -> bytes:
    """Adds the checksum and takes out the zeros (COBS), so that a zero marks the end."""
    data = message + struct.pack("<I", zlib.crc32(message))
    out = bytearray(b"\0")
    block = bytearray()
    for byte in data:
        if len(block) == 254:
            out += bytes([255]) + block
            block.clear()
        if byte == 0:
            out += bytes([len(block) + 1]) + block
            block.clear()
        else:
            block.append(byte)
    return bytes(out + bytes([len(block) + 1]) + block + b"\0")


def unpack(frame: bytes) -> Optional[bytes]:
    """The message in a frame without its zeros, or None when it is damaged."""
    out = bytearray()
    at = 0
    while at < len(frame):
        code = frame[at]
        if code == 0 or at + code > len(frame):
            return None
        out += frame[at + 1 : at + code]
        at += code
        if code < 255 and at < len(frame):
            out.append(0)
    if len(out) <= 4 or struct.unpack("<I", out[-4:])[0] != zlib.crc32(out[:-4]):
        return None
    return bytes(out[:-4])


# --- Talking to the tracker ---------------------------------------------------------------------


class Port(Protocol):
    def read(self, size: int) -> bytes: ...
    def write(self, data: bytes) -> object: ...
    def close(self) -> None: ...


@dataclass
class Hello:
    version: int
    recording: bool
    walk: int
    device: int
    used_slots: int
    slots: int
    route_size: int
    route_crc: int
    route_room: int


@dataclass
class ListedWalk:
    number: int
    has_ended: bool
    first: int
    end: int
    slots: int


@dataclass
class Member:
    """One line of the team, as the tracker knows it."""

    name: str
    is_own: bool
    was_heard: bool
    heard_ago: int  # seconds
    place: Optional[tuple[float, float]]
    age: int  # of the place, in seconds
    sos: str
    radius: Optional[int] = None  # metres around an estimated place, or None when GPS gave it


SOS = ("", "SOS, nobody confirmed yet", "SOS, confirmed", "")


@dataclass
class Tracker:
    """Opens the port again when the cable was out, and then goes on where it was."""

    open_port: Callable[[], Port]
    patience: float = 30.0  # seconds without a cable
    wait: float = 1.0  # seconds for one reply
    _port: Optional[Port] = None
    _number: int = 0
    _received: bytearray = field(default_factory=bytearray)

    def ask(self, code: int, data: bytes = b"", wait: Optional[float] = None) -> bytes:
        give_up = time.monotonic() + max(self.patience, 2 * (wait or 0))
        while True:
            try:
                return self._ask_once(code, data, wait or self.wait)
            except (OSError, CableOut) as error:
                self.close()
                if time.monotonic() > give_up:
                    raise CableOut("The tracker does not answer. Check the cable.") from error
                time.sleep(0.2)

    def _ask_once(self, code: int, data: bytes, wait: float) -> bytes:
        if self._port is None:
            self._port = self.open_port()
            self._received.clear()
        self._number = (self._number + 1) % 256
        self._port.write(pack(bytes([code, self._number]) + data))
        end = time.monotonic() + wait
        while time.monotonic() < end:
            self._received += self._port.read(4096)
            while 0 in self._received:
                frame, _, rest = self._received.partition(b"\0")
                self._received = bytearray(rest)
                reply = unpack(bytes(frame))
                if reply is None or len(reply) < 2 or reply[1] != self._number:
                    continue
                if reply[0] == REFUSED:
                    raise Refused(reply[2])
                if reply[0] == code | REPLY:
                    return reply[2:]
        raise CableOut("No reply.")

    def close(self) -> None:
        if self._port is not None:
            try:
                self._port.close()
            except OSError:
                pass
        self._port = None

    def hello(self) -> Hello:
        reply = self.ask(HELLO)
        if reply[0] != VERSION:
            raise TrackerError("The tracker speaks another version. Update this tool.")
        fields = struct.unpack("<BBHQIIIII", reply[:32])
        return Hello(fields[0], bool(fields[1]), *fields[2:])

    def walks(self) -> list[ListedWalk]:
        out: list[ListedWalk] = []
        start = 0
        while True:
            reply = self.ask(WALKS, struct.pack("<I", start))
            (start,) = struct.unpack("<I", reply[:4])
            for number, flags, _, first, end, _, slots in struct.iter_unpack("<HBBIIII", reply[4:]):
                out.append(ListedWalk(number, bool(flags & 1), first, end, slots))
            if start == 0:
                return out

    def copy(self, walk: ListedWalk) -> bytes:
        out = bytearray()
        at = walk.first
        while at < walk.end:
            reply = self.ask(SLOTS, struct.pack("<II", at, walk.end))
            (at,) = struct.unpack("<I", reply[:4])
            out += reply[4:]
        if len(out) != walk.slots * SLOT:
            raise TrackerError(f"Walk {walk.number} did not arrive whole.")
        return bytes(out)

    def send_route(self, text: bytes) -> None:
        crc = zlib.crc32(text)
        announce = struct.pack("<II", len(text), crc)
        # Emptying the flash takes a while.
        (at,) = struct.unpack("<I", self.ask(BEGIN_ROUTE, announce, wait=10)[:4])
        while at < len(text):
            part = text[at : at + ROUTE_PART_SIZE]
            (at,) = struct.unpack("<I", self.ask(ROUTE_PART, struct.pack("<I", at) + part)[:4])
        hello = self.hello()
        if (hello.route_size, hello.route_crc) != (len(text), crc):
            raise TrackerError("The route did not arrive.")

    def end_walk(self, number: int) -> None:
        self.ask(END_WALK, struct.pack("<I", number))

    def erase(self, used_slots: int, last_walk: int) -> None:
        # Up to half a second for each sector of 4 kB in the slowest case.
        self.ask(ERASE_WALKS, struct.pack("<II", used_slots, last_walk), wait=240)

    def set_up_team(self, own: int, key: bytes, names: list[str]) -> None:
        message = bytes([own]) + key + bytes([len(names)])
        for name in names:
            text = name.encode()
            message += bytes([len(text)]) + text
        self.ask(SET_UP_TEAM, message, wait=5)

    def team(self) -> list[Member]:
        reply = self.ask(TEAM)
        own, count = reply[0], reply[1]
        at = 4
        out = []
        for number in range(1, count + 1):
            flags, sos, heard_ago, age, latitude, longitude, radius, size = (
                struct.unpack_from("<BBIIiiHB", reply, at)
            )
            at += 21
            name = reply[at : at + size].decode(errors="replace")
            at += size
            place = (latitude / 1e7, longitude / 1e7) if flags & 2 else None
            out.append(
                Member(
                    name,
                    number == own,
                    bool(flags & 1),
                    heard_ago,
                    place,
                    age,
                    SOS[sos & 3],
                    radius if flags & 4 else None,
                )
            )
        return out


# --- Walks --------------------------------------------------------------------------------------


@dataclass
class Point:
    time: float
    latitude: float
    longitude: float
    radius: Optional[int] = None  # metres around an estimate, or None when GPS gave the point


def signed(value: int) -> int:
    return value - 0x1000 if value & 0x800 else value


def points_of(walk: bytes) -> list[Point]:
    """Takes the slots apart as docs/track.md describes. Points from before the clock was set get
    their time from the first slot after it. Without one they are left out."""
    timed: list[tuple[bool, int, Optional[tuple[int, int]], Optional[int]]] = []
    for at in range(0, len(walk), SLOT):
        slot = walk[at : at + SLOT]
        if slot[0] != 0x7A or slot[1] not in (0x13, 0x15):  # version 1, points and estimates
            continue
        flags, count = slot[2], slot[3]
        start, latitude, longitude = struct.unpack("<Iii", slot[4:16])
        radius = 5 * slot[29] if slot[1] == 0x15 else None
        differences = [(0, 0)]
        for i in range(16, 28, 3):
            both = int.from_bytes(slot[i : i + 3], "little")
            differences.append((signed(both & 0xFFF), signed(both >> 12)))
        for i in range(count):
            place = None
            if flags >> i & 1:
                north, east = differences[i]
                place = (latitude + north, longitude + east)
            timed.append((bool(flags & 0x20), start + 2 * i, place, radius))
    shift: Optional[int] = None
    for (was_set, before, *_), (is_set, after, *_) in zip(timed, timed[1:]):
        if is_set and not was_set:
            shift = after - before - 2
            break
    out = []
    for is_set, seconds, place, radius in timed:
        if place is not None and (is_set or shift is not None):
            moment = seconds if is_set else seconds + (shift or 0)
            out.append(Point(moment, place[0] / 1e6, place[1] / 1e6, radius))
    return out


def saved_places(walk: bytes) -> list[tuple[float, float]]:
    """The places that the walker saved on the way."""
    out = []
    for at in range(0, len(walk), SLOT):
        if walk[at] == 0x7A and walk[at + 1] == 0x14:
            latitude, longitude = struct.unpack("<ii", walk[at + 8 : at + 16])
            out.append((latitude / 1e6, longitude / 1e6))
    return out


@dataclass
class Heard:
    """A message of a teammate, as it arrived (TT-18)."""

    time: int
    clock_was_set: bool
    sender: int
    setting: int
    power: int  # dBm
    strength: Optional[int]  # dBm
    to_noise: Optional[float]  # dB
    missed: Optional[int]  # messages of this sender since the one before
    place: Optional[tuple[float, float]]  # of the sender
    is_estimated: bool


def heard_in(walk: bytes) -> list[Heard]:
    out = []
    for at in range(0, len(walk), SLOT):
        slot = walk[at : at + SLOT]
        if slot[0] != 0x7A or slot[1] != 0x16:
            continue
        (start,) = struct.unpack("<I", slot[4:8])
        for i in range(slot[2] & 0x1F):
            who, strength, to_noise, missed = struct.unpack("<BBbB", slot[8 + 11 * i : 12 + 11 * i])
            rest = int.from_bytes(slot[12 + 11 * i : 19 + 11 * i], "little")
            latitude = (rest >> 5 & 0x1FFFFFF) / 1e5 - 90
            longitude = (rest >> 30 & 0x3FFFFFF) / 1e5 - 180
            out.append(
                Heard(
                    time=start + i * slot[3],
                    clock_was_set=bool(slot[2] & 0x20),
                    sender=who & 0xF,
                    setting=who >> 4 & 3,
                    power=rest & 0x1F,
                    strength=-strength if missed & 0x80 else None,
                    to_noise=to_noise / 4 if missed & 0x80 else None,
                    missed=None if missed & 0x7F == 0x7F else missed & 0x7F,
                    place=(latitude, longitude) if who & 0x80 else None,
                    is_estimated=bool(who & 0x40),
                )
            )
    return out


def metres_between(a: tuple[float, float], b: tuple[float, float]) -> float:
    east = (b[1] - a[1]) * math.cos(math.radians(a[0]))
    return math.hypot(b[0] - a[0], east) * METRES_PER_DEGREE


def to_csv(heard: list[Heard], points: list[Point]) -> str:
    """One line for each message. The distance needs a point of the own track from about the same
    moment."""
    out = io.StringIO()
    table = csv.writer(out, lineterminator="\n")
    table.writerow(
        "time sender strength_dbm snr_db missed mhz spreading_factor power_dbm latitude longitude "
        "estimated own_latitude own_longitude distance_m".split()
    )
    at = 0
    for one in heard:
        own: Optional[Point] = None
        if one.clock_was_set and points:
            while at + 1 < len(points) and points[at + 1].time <= one.time:
                at += 1
            if abs(points[at].time - one.time) <= 10:
                own = points[at]
        mhz, factor = RADIO_SETTINGS[one.setting]
        distance = (
            round(metres_between((own.latitude, own.longitude), one.place))
            if own and one.place
            else None
        )
        table.writerow(
            [
                iso(one.time) if one.clock_was_set else "",
                one.sender,
                one.strength,
                one.to_noise,
                one.missed,
                mhz,
                factor,
                one.power,
                *(f"{x:.5f}" for x in one.place or ()),
                *(("", "") if one.place is None else ()),
                int(one.is_estimated),
                *((f"{own.latitude:.6f}", f"{own.longitude:.6f}") if own else ("", "")),
                distance,
            ]
        )
    return out.getvalue()


def iso(seconds: float) -> str:
    return datetime.fromtimestamp(seconds, timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")


def to_gpx(points: list[Point], name: str, saved: list[tuple[float, float]]) -> str:
    gpx = ET.Element(
        "gpx", version="1.1", creator="team tracker", xmlns="http://www.topografix.com/GPX/1/1"
    )
    for number, (latitude, longitude) in enumerate(saved, 1):
        place = ET.SubElement(gpx, "wpt", lat=f"{latitude:.6f}", lon=f"{longitude:.6f}")
        ET.SubElement(place, "name").text = f"Point {number}"
    track = ET.SubElement(gpx, "trk")
    ET.SubElement(track, "name").text = name
    segment: Optional[ET.Element] = None
    before: Optional[Point] = None
    for point in points:
        if segment is None or before is None or point.time - before.time > 60:
            segment = ET.SubElement(track, "trkseg")
        item = ET.SubElement(
            segment, "trkpt", lat=f"{point.latitude:.6f}", lon=f"{point.longitude:.6f}"
        )
        ET.SubElement(item, "time").text = iso(point.time)
        if point.radius is not None:
            ET.SubElement(item, "cmt").text = f"Estimated without GPS, within {point.radius} m"
        before = point
    return ET.tostring(gpx, encoding="unicode", xml_declaration=True) + "\n"


# --- Routes -------------------------------------------------------------------------------------


def read_gpx(text: str) -> tuple[str, list[tuple[float, float]]]:
    try:
        root = ET.fromstring(text)
    except ET.ParseError as error:
        raise TrackerError(f"This is not a GPX file: {error}") from error
    points = []
    name = ""
    for item in root.iter():
        tag = item.tag.rsplit("}", 1)[-1]
        if tag in ("trkpt", "rtept"):
            points.append((float(item.attrib["lat"]), float(item.attrib["lon"])))
        elif tag == "name" and not name:
            name = (item.text or "").strip()
    if len(points) < 2:
        raise TrackerError("The file holds no route.")
    return name, points


def shorten(points: list[tuple[float, float]], most: int) -> tuple[list[int], float]:
    """Douglas-Peucker: keeps the points that matter most. Returns their numbers, and how many metres
    the others are from the line."""
    scale = math.cos(math.radians(points[0][0]))
    flat = [(p[1] * scale * METRES_PER_DEGREE, p[0] * METRES_PER_DEGREE) for p in points]

    def furthest(first: int, last: int) -> tuple[float, int]:
        (ax, ay), (bx, by) = flat[first], flat[last]
        dx, dy = bx - ax, by - ay
        size = dx * dx + dy * dy
        worst, at = 0.0, first
        for i in range(first + 1, last):
            px, py = flat[i][0] - ax, flat[i][1] - ay
            t = max(0.0, min(1.0, (px * dx + py * dy) / size)) if size else 0.0
            distance = math.hypot(px - t * dx, py - t * dy)
            if distance > worst:
                worst, at = distance, i
        return worst, at

    kept = {0, len(points) - 1}
    pieces = [(*furthest(0, len(points) - 1), 0, len(points) - 1)]
    while len(kept) < most:
        worst = max(pieces)
        if worst[0] <= 1.0:
            break
        pieces.remove(worst)
        _, at, first, last = worst
        kept.add(at)
        pieces += [(*furthest(first, at), first, at), (*furthest(at, last), at, last)]
    return sorted(kept), max(pieces)[0]


def to_route(name: str, points: list[tuple[float, float]]) -> bytes:
    """The format of the routes app, version 1. A GPX file has no turns, so the tracker gets none."""
    kept, error = shorten(points, MOST_POINTS)
    pairs: list[int] = []
    latitude = longitude = 0
    for i in kept:
        north, east = round(points[i][0] * 1e5), round(points[i][1] * 1e5)
        pairs += [north - latitude, east - longitude]
        latitude, longitude = north, east
    if math.ceil(error) > 100:
        raise TrackerError("This route is too long for the tracker.")
    route = {
        "v": 1,
        "name": name[:40],
        "err": math.ceil(error),
        "pts": pairs,
        "cues": [[len(kept) - 1, 10, "Finish"]],
    }
    return json.dumps(route, separators=(",", ":"), ensure_ascii=True).encode()


# --- Commands -----------------------------------------------------------------------------------


def file_name(device: int, number: int, data: bytes, points: list[Point]) -> str:
    """The same walk always gets the same name, so a second copy replaces nothing else."""
    digest = hashlib.sha256(struct.pack("<Q", device) + data).hexdigest()[:8]
    day = iso(points[0].time)[:10] if points else "no-date"
    return f"{day}-walk-{number}-{digest}.gpx"


def copy_walks(tracker: Tracker, folder: Path, erase: bool, end: bool) -> list[Path]:
    hello = tracker.hello()
    if hello.recording and end:
        tracker.end_walk(hello.walk)
        hello = tracker.hello()
    folder.mkdir(parents=True, exist_ok=True)
    files = []
    for walk in tracker.walks():
        if not walk.has_ended and walk.number == hello.walk and hello.recording:
            print(f"Walk {walk.number} is still being recorded. Add --end to end it.")
            continue
        data = tracker.copy(walk)
        points = points_of(data)
        path = folder / file_name(hello.device, walk.number, data, points)
        if path.exists():
            print(f"Walk {walk.number} was copied before: {path}")
        else:
            part = path.with_suffix(".part")
            text = to_gpx(points, f"Walk {walk.number}", saved_places(data))
            part.write_text(text, encoding="utf-8")
            part.replace(path)
            if heard := heard_in(data):
                signals = path.with_suffix(".signals.csv")
                signals.write_text(to_csv(heard, points), encoding="utf-8")
                print(f"{len(heard)} messages of teammates: {signals}")
            print(f"Walk {walk.number}, {len(points)} points: {path}")
        files.append(path)
    if erase:
        if hello.recording:
            raise TrackerError("Nothing was erased, because a walk is being recorded. Add --end.")
        tracker.erase(hello.used_slots, hello.walk)
        print("The walks are erased from the tracker.")
    return files


def set_up_team(
    tracker: Tracker, names: list[str], next_tracker: Callable[[str], object]
) -> None:
    """Gives every tracker the same new key. The key is shown to nobody and kept nowhere else, so a
    team that changes is set up again as a whole."""
    if not 2 <= len(names) <= MOST_MEMBERS:
        raise TrackerError(f"A team has 2 to {MOST_MEMBERS} members.")
    if len(set(names)) < len(names):
        raise TrackerError("Two members have the same name.")
    for name in names:
        if not name.isprintable() or not 1 <= len(name.encode()) <= MOST_NAME_BYTES:
            raise TrackerError(f"A name has 1 to {MOST_NAME_BYTES} letters: {name!r}")
    key = secrets.token_bytes(32)
    done: set[int] = set()
    for own, name in enumerate(names, 1):
        next_tracker(name)
        device = tracker.hello().device
        if device in done:
            raise TrackerError("This is the same tracker as before. Start again with the first.")
        tracker.set_up_team(own, key, names)
        done.add(device)
        tracker.close()


def show_team(members: list[Member]) -> str:
    if not members:
        return "This tracker is in no team."
    lines = []
    for member in members:
        if member.place is None:
            text = "no position yet" if member.was_heard else "not heard yet"
        else:
            latitude, longitude = member.place
            text = f"{latitude:.5f}, {longitude:.5f}, {member.age} s ago"
            if member.radius is not None:
                text += f", estimated within {member.radius} m"
        name = f"{member.name} (this tracker)" if member.is_own else member.name
        lines.append(f"{name}: {text}" + (f". {member.sos}" if member.sos else ""))
    return "\n".join(lines)


def find_port() -> str:
    from serial.tools import list_ports

    ports = [port.device for port in list_ports.comports() if port.vid is not None]
    if len(ports) != 1:
        found = ", ".join(ports) or "none"
        raise TrackerError(f"Choose the port with --port. Found: {found}")
    return ports[0]


def main(arguments: Optional[list[str]] = None) -> int:
    parser = argparse.ArgumentParser(description=(__doc__ or "").split("\n", 1)[0])
    parser.add_argument("--port", help="such as /dev/ttyACM0 or COM3")
    commands = parser.add_subparsers(dest="command", required=True)
    commands.add_parser("list", help="show what is on the tracker")
    send = commands.add_parser("send", help="send a route")
    send.add_argument("file", type=Path, help="a GPX file, for example from the routes app")
    copy = commands.add_parser("copy", help="copy all walks as GPX")
    copy.add_argument("folder", type=Path)
    copy.add_argument("--end", action="store_true", help="first end the walk that is under way")
    copy.add_argument("--erase", action="store_true", help="then erase the walks from the tracker")
    team = commands.add_parser("team", help="show the team, or set up a new one")
    team.add_argument("names", nargs="*", help="everyone in the new team, such as Anna Bram Cleo")
    options = parser.parse_args(arguments)

    try:
        import serial
    except ImportError:
        print("Install pyserial first: python3 -m pip install pyserial", file=sys.stderr)
        return 1

    try:
        # Each tracker of a team may get another port. Otherwise it stays the same, so that the tool
        # waits for it when the cable is out.
        is_team = options.command == "team" and options.names
        name = options.port or (None if is_team else find_port())
        tracker = Tracker(lambda: serial.Serial(name or find_port(), 115200, timeout=0.05, write_timeout=2))
        try:
            if options.command == "list":
                hello = tracker.hello()
                print(f"Tracker {hello.device:x}, {hello.used_slots * 100 // hello.slots}% full")
                print("It has a route." if hello.route_size else "It has no route.")
                for walk in tracker.walks():
                    print(f"Walk {walk.number}" + ("" if walk.has_ended else ", not ended"))
            elif options.command == "send":
                title, points = read_gpx(options.file.read_text(encoding="utf-8"))
                tracker.send_route(to_route(title or options.file.stem, points))
                print("The route is on the tracker.")
            elif options.command == "team" and options.names:
                set_up_team(
                    tracker,
                    options.names,
                    lambda who: input(f"Connect the tracker of {who} and press Enter. "),
                )
                print("The team is ready.")
            elif options.command == "team":
                print(show_team(tracker.team()))
            else:
                copy_walks(tracker, options.folder, options.erase, options.end)
        finally:
            tracker.close()
    except (TrackerError, OSError) as error:
        print(error, file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
