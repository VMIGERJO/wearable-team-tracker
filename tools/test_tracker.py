"""Runs the tool against the simulated tracker, over a pseudo-terminal (TT-13).

Needs the build of the C++ code: USB_DEVICE=build/usb_device python3 -m unittest discover tools
"""

from __future__ import annotations

import csv
import math
import os
import struct
import subprocess
import tempfile
import unittest
import xml.etree.ElementTree as ET
from pathlib import Path

import serial

import tracker as tool

DEVICE = Path(os.environ.get("USB_DEVICE", Path(__file__).parent.parent / "build" / "usb_device"))
NAMESPACE = {"g": "http://www.topografix.com/GPX/1/1"}
ROUTE = """<gpx version="1.1" xmlns="http://www.topografix.com/GPX/1/1"><trk><name>Dunes</name><trkseg>
{points}</trkseg></trk></gpx>"""


def gpx_route(count: int) -> str:
    """A winding path with a point every 11 metres or so."""
    points = "".join(
        f'<trkpt lat="{51.5 + i * 0.0001:.6f}" lon="{3.0 + math.sin(i * 0.3) * 0.0006:.6f}"/>'
        for i in range(count)
    )
    return ROUTE.format(points=points)


class WithDevice(unittest.TestCase):
    def start(self, seconds: int, pull_after: int = 0, team: str = "") -> tool.Tracker:
        device = subprocess.Popen(
            [DEVICE, str(seconds), str(pull_after), team], stdout=subprocess.PIPE, text=True
        )
        self.addCleanup(device.stdout.close)
        self.addCleanup(device.wait)
        self.addCleanup(device.kill)
        self.port = device.stdout.readline().strip()
        tracker = tool.Tracker(
            lambda: serial.Serial(self.port, timeout=0.02, write_timeout=2), wait=0.3
        )
        self.addCleanup(tracker.close)
        return tracker

    def test_tt13_copies_a_walk_once_and_erases_it(self) -> None:
        tracker = self.start(1200)
        with tempfile.TemporaryDirectory() as name:
            folder = Path(name)
            self.assertEqual(tool.copy_walks(tracker, folder, erase=False, end=False), [])
            with self.assertRaises(tool.TrackerError):
                tool.copy_walks(tracker, folder, erase=True, end=False)
            files = tool.copy_walks(tracker, folder, erase=False, end=True)
            self.assertEqual(len(files), 1)
            self.assertIn("2027-01-04-walk-1-", files[0].name)
            again = tool.copy_walks(tracker, folder, erase=True, end=False)
            self.assertEqual(again, files)
            self.assertEqual(list(folder.iterdir()), files)
            self.assertEqual(tracker.walks(), [])
            points = ET.parse(files[0]).getroot().findall(".//g:trkpt", NAMESPACE)
            # One every two seconds, except while GPS searched.
            self.assertGreater(len(points), 590)
            self.assertTrue(all(51.4 < float(p.attrib["lat"]) < 51.6 for p in points))

    def test_tt10_estimates_are_marked_in_the_file(self) -> None:
        tracker = self.start(1200, team="estimate")
        tracker.end_walk(1)
        points = tool.points_of(tracker.copy(tracker.walks()[0]))
        self.assertGreater(len(points), 590)
        start = points[0].time
        for point in points:
            if abs(point.time - start - 600) > 10:
                self.assertEqual(point.radius is not None, point.time - start > 600)
        self.assertGreater(points[-1].radius, 50)
        root = ET.fromstring(tool.to_gpx(points, "Walk 1", []))
        comments = [c.text for c in root.findall(".//g:trkpt/g:cmt", NAMESPACE)]
        self.assertEqual(len(comments), sum(p.radius is not None for p in points))
        self.assertEqual(comments[-1], f"Estimated without GPS, within {points[-1].radius} m")

    def test_tt18_copies_how_well_each_message_arrived(self) -> None:
        tracker = self.start(1200, team="team")
        with tempfile.TemporaryDirectory() as name:
            (file,) = tool.copy_walks(tracker, Path(name), erase=False, end=True)
            with file.with_suffix(".signals.csv").open(encoding="utf-8") as table:
                rows = list(csv.DictReader(table))
        # Two teammates who send about every 50 seconds.
        self.assertGreater(len(rows), 40)
        self.assertEqual({row["sender"] for row in rows}, {"2", "3"})
        self.assertEqual({(row["mhz"], row["power_dbm"]) for row in rows},
                         {("868.3", "14"), ("869.525", "22")})
        for row in rows:
            self.assertRegex(row["time"], "^2027-01-04T09:")
            self.assertLess(int(row["strength_dbm"]), -40)
        placed = [row for row in rows if row["latitude"] and row["distance_m"]]
        self.assertGreater(len(placed), 35)
        # They started 200 and 400 metres further along the path.
        self.assertTrue(all(50 < int(row["distance_m"]) < 600 for row in placed))
        self.assertEqual([row["missed"] for row in rows].count(""), 2)

    def test_tt13_goes_on_after_every_pulled_cable(self) -> None:
        whole = self.start(1200)
        whole.end_walk(1)
        expected = whole.copy(whole.walks()[0])
        pulled = self.start(1200, pull_after=5000)
        pulled.end_walk(1)
        self.assertEqual(pulled.copy(pulled.walks()[0]), expected)

    def test_tt13_sends_a_route(self) -> None:
        tracker = self.start(10, pull_after=3000)
        name, points = tool.read_gpx(gpx_route(3000))
        text = tool.to_route(name, points)
        self.assertGreater(len(text), 5000)
        tracker.send_route(text)
        self.assertEqual(tracker.hello().route_size, len(text))

    def test_tt13_the_commands_work(self) -> None:
        self.start(300).close()
        with tempfile.TemporaryDirectory() as name:
            file = Path(name) / "dunes.gpx"
            file.write_text(gpx_route(100), encoding="utf-8")
            self.assertEqual(tool.main(["--port", self.port, "send", str(file)]), 0)
            self.assertEqual(tool.main(["--port", self.port, "list"]), 0)
            self.assertEqual(tool.main(["--port", self.port, "copy", name, "--end", "--erase"]), 0)
            self.assertEqual(len(list(Path(name).glob("*walk-1*.gpx"))), 1)
            file.write_text("<gpx/>", encoding="utf-8")
            self.assertEqual(tool.main(["--port", self.port, "send", str(file)]), 1)

    def test_tt01_shows_the_team_with_its_positions(self) -> None:
        members = self.start(300, team="team").team()
        self.assertEqual([member.name for member in members], ["Anna", "Bram", "Cleo"])
        self.assertEqual([member.is_own for member in members], [True, False, False])
        for member in members:
            self.assertTrue(51.4 < member.place[0] < 51.6)
            self.assertTrue(2.9 < member.place[1] < 3.1)
            self.assertLessEqual(member.age, 61)
        self.assertIn("Anna (this tracker): 51.5", tool.show_team(members))

    def test_tt01_sets_up_a_team(self) -> None:
        tracker = self.start(10, pull_after=3000)
        self.assertEqual(tracker.team(), [])
        tracker.set_up_team(2, bytes(range(32)), ["An", "Zoë"])
        an, zoe = tracker.team()
        self.assertEqual((an.name, an.was_heard, an.place), ("An", False, None))
        self.assertEqual((zoe.name, zoe.is_own), ("Zoë", True))
        with self.assertRaises(tool.Refused):
            tracker.set_up_team(3, bytes(range(32)), ["An", "Zoë"])
        self.assertEqual(len(tracker.team()), 2)
        asked = []
        with self.assertRaisesRegex(tool.TrackerError, "same tracker"):
            tool.set_up_team(tracker, ["An", "Bo"], asked.append)
        self.assertEqual(asked, ["An", "Bo"])


class Alone(unittest.TestCase):
    def test_tt13_frames_are_those_of_the_device(self) -> None:
        # The same bytes as in tests/frame_test.cpp.
        self.assertEqual(tool.pack(bytes([1, 7])), bytes([0, 7, 1, 7, 0x1D, 0xB6, 0xA6, 0xC6, 0]))
        for size in (1, 249, 250, 251, 254, 255, 509, 1100):
            for message in (bytes(size), b"\x01" * size, bytes(i % 256 for i in range(size))):
                self.assertEqual(tool.unpack(tool.pack(message)[1:-1]), message)

    def test_tt13_saved_places_are_in_the_file(self) -> None:
        slot = bytes([0x7A, 0x14, 0x20, 1]) + struct.pack("<Iii", 1, 51_500_000, -3_000_000)
        saved = tool.saved_places(bytes(32) + slot.ljust(32, b"\0"))
        self.assertEqual(saved, [(51.5, -3.0)])
        place = ET.fromstring(tool.to_gpx([], "Walk 1", saved)).find("g:wpt", NAMESPACE)
        self.assertEqual(place.attrib, {"lat": "51.500000", "lon": "-3.000000"})

    def test_tt14_points_without_a_position_do_not_move_the_others(self) -> None:
        # Points 2, 3 and 5 of a slot have a position. The place of a difference tells its point.
        pairs = [0, 0, 7 | 9 << 12, 0, 20 | 30 << 12]
        slot = bytes([0x7A, 0x13, 0b110110, 5]) + struct.pack("<Iii", 100, 51_500_000, 3_000_000)
        slot += b"".join(pair.to_bytes(3, "little") for pair in pairs[1:]) + bytes(4)
        points = tool.points_of(slot + bytes(0))
        self.assertEqual(
            [(p.time, p.latitude, p.longitude) for p in points],
            [(102, 51.5, 3.0), (104, 51.500007, 3.000009), (108, 51.50002, 3.00003)],
        )

    def test_tt13_a_shortened_route_stays_close(self) -> None:
        _, points = tool.read_gpx(gpx_route(3000))
        kept, error = tool.shorten(points, 800)
        self.assertEqual(len(kept), 800)
        self.assertLess(error, 25)
        straight = [(51.5 + i * 1e-4, 3.0) for i in range(50)]
        self.assertEqual(tool.shorten(straight, 800), ([0, 49], tool.shorten(straight, 800)[1]))

    def test_tt01_refuses_a_wrong_team_before_it_asks_for_a_tracker(self) -> None:
        for names in (["An"], ["x"] * 2, [str(i) for i in range(10)], ["An", "thirteen byte"]):
            with self.assertRaises(tool.TrackerError):
                tool.set_up_team(None, names, self.fail)


if __name__ == "__main__":
    unittest.main()
