"""Exercise both ends of the actual SysEx protocol without WinMM or FL Studio."""
from types import SimpleNamespace as Module
from unittest.mock import Mock
import math
import sys
import time
import unittest
from radio import Bridge, Link, CURVES, FIELDS, World
from world import PACKET
from winmidi import HEADER

for key in ("device", "general", "patterns", "transport", "plugins", "mixer", "arrangement"):
    sys.modules[key] = Module()
import device_OASIS as fl


class Sim:
    def __init__(self):
        self.events = []
        self.playing = self.song = self.rec = False
        self.starts = 0
        self.track = "Fruity Peak Controller"
        self.values = {(0, 0, 0): .54, (0, 1, 3): .2, (1, 1, 3): .33}
        fl.mixer.trackCount = lambda: 3
        fl.plugins.isValid = lambda i, s: (i, s) in ((0, 0), (1, 3))
        fl.plugins.getPluginName = lambda i, s, user=0: self.track if i == 0 else (
            "Météo" if user else "Fruity X-Y Controller")
        fl.plugins.getParamCount = lambda i, s: i+1
        fl.plugins.getParamName = lambda p, i, s: ("X", "Y")[p] if i else "Peak base"
        fl.plugins.getParamValue = lambda *dest: self.values[dest]
        fl.plugins.setParamValue = lambda value, *dest: self.values.__setitem__(dest, value)
        fl.general.getRecPPQ = lambda: 96
        fl.general.getVersion = lambda: 40
        fl.general.getProjectTitle = lambda: "Étude"
        fl.device.midiOutSysex = self.receive
        fl.patterns.patternNumber = lambda: 2
        fl.patterns.getPatternLength = lambda n: 4
        fl.transport.getLoopMode = lambda: self.song
        fl.transport.isPlaying = lambda: self.playing
        fl.transport.isRecording = lambda: self.rec
        fl.transport.setSongPos = Mock()
        fl.transport.start = self.start
        fl.transport.stop = lambda: setattr(self, "playing", False)
        fl.arrangement.selectionStart = lambda: 384
        fl.arrangement.selectionEnd = lambda: 768

    def start(self):
        self.playing = True
        self.starts += 1

    def send(self, *args):
        event = Module(sysex=HEADER + "|".join(args).encode("ascii") + b"\xf7", handled=False)
        fl.OnSysEx(event)
        assert event.handled

    def receive(self, data):
        assert data.startswith(HEADER) and max(data[1:-1]) < 128
        self.events.append(data[len(HEADER):-1].decode("ascii").split("|"))

    def poll(self):
        while self.events:
            yield self.events.pop(0)


class TestRadio(unittest.TestCase):
    def setUp(self):
        fl.OnProjectLoad(100)
        self.sim = Sim()
        self.bridge = Bridge()
        self.bridge.port = self.sim
        self.bridge.scan()
        self.bridge.tick(False, {}, {})
        self.assertTrue(self.bridge.ready)
        self.assertEqual(len(self.bridge.catalog), 3)
        self.assertIn("Météo", self.bridge.catalog["1"][0])
        self.links = {self.bridge.catalog["1"][1]: Link("hour", 6, 20, 15, 85, CURVES[0], False)}

    def tick(self, on=True):
        self.bridge.tick(on, {"hour": 13}, self.links)

    def test_mapping(self):
        for curve in CURVES:
            for inv in (False, True):
                link = Link("rain", .5, 1.5, 10, 90, curve, inv)
                self.assertAlmostEqual(link.sample(-1), 90 if inv else 10)
                self.assertAlmostEqual(link.sample(2), 10 if inv else 90)
                middle = link.sample(1.)
                self.assertTrue(10 < middle < 90)
        for lo, hi in ((1,1), (2,1), (0, math.inf)):
            with self.assertRaises(ValueError):
                Link("km", lo, hi, 0, 100, CURVES[0], False)

    def test_performance(self):
        for _ in range(1000):
            self.tick()
        self.assertEqual(self.sim.starts, 1)
        self.assertAlmostEqual(self.sim.values[0, 1, 3], .5, places=4)
        self.assertEqual(self.sim.values[1, 1, 3], .33)
        self.tick(False)
        self.assertFalse(self.sim.playing)
        self.assertEqual(self.sim.values[0, 1, 3], .2)

    def test_remove_live(self):
        self.tick()
        self.links.clear()
        self.tick()
        self.assertAlmostEqual(self.sim.values[0, 1, 3], .2)
        self.assertEqual(self.sim.starts, 1)
        self.assertTrue(self.sim.playing)

    def test_playlist(self):
        self.sim.song = True
        self.tick()
        fl.transport.setSongPos.assert_called_once_with(384, 2)
        self.tick(False)
        fl.arrangement.selectionEnd = lambda: 1152
        self.tick()
        self.tick()
        self.assertFalse(self.bridge.ready or self.sim.playing)

    def test_stale_catalog(self):
        self.sim.track = "Other"
        self.links = {self.bridge.catalog["0"][1]: next(iter(self.links.values()))}
        self.tick()
        self.tick()
        self.assertFalse(self.bridge.ready)
        self.assertEqual(self.sim.values[0, 0, 0], .54)

    def test_project_change(self):
        fl.OnProjectLoad(0)
        fl.OnProjectLoad(100)
        self.tick()
        self.assertFalse(self.bridge.ready or self.sim.playing)

    def test_record(self):
        self.sim.rec = True
        self.tick()
        self.tick()
        self.assertFalse(self.bridge.ready or self.sim.playing)

    def test_watchdog(self):
        self.tick()
        fl.heartbeat = time.monotonic() - 5
        fl.OnIdle()
        self.assertFalse(self.sim.playing)

    def test_page(self):
        data = bytearray(PACKET.pack(3, 1., *range(len(FIELDS))))
        w = World(data)
        self.assertFalse(w.read()[0])
        data[0] = 4
        self.assertTrue(w.read()[0])
        self.assertEqual(w.values["speed"], list(FIELDS).index("speed"))
        w.when -= 2
        self.assertFalse(w.read()[0])


if __name__ == "__main__":
    unittest.main()
