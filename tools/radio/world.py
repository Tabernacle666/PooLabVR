"""RadioFeed.h wire format and FL controller transfer functions."""
import math
import mmap
import struct
import time
from dataclasses import dataclass

FIELDS = {
    "hour": ("Heure solaire", 0, 24),
    "season": ("Saison · année écoulée", 0, 1),
    "winter": ("Saison · été → hiver", 0, 1),
    "weather": ("Précipitations", 0, 2),
    "rain": ("Pluie", 0, 2),
    "snow": ("Neige", 0, 2),
    "wind": ("Vent · m/s", 0, 30),
    "alt": ("Altitude · m", 0, 2000),
    "grade": ("Pente · %", -10, 10),
    "speed": ("Vitesse · km/h", 0, 260),
    "rpm": ("Régime · tr/min", 550, 8800),
    "gas": ("Accélérateur", 0, 1),
    "load": ("Charge moteur", 0, 1),
    "gear": ("Rapport · R à 6", -1, 6),
    "brake": ("Frein", 0, 1),
    "grip": ("Adhérence", 0, 1),
    "km": ("Transcanadienne · km", 0, 4827),
    "streets": ("Réseau routier · Montréal", 0, 1),
}
CURVES = ("Linéaire", "Exponentielle", "Logarithmique")
PACKET = struct.Struct("<I19f")


@dataclass(frozen=True)
class Link:
    source: str
    low: float
    high: float
    a: float
    b: float
    curve: str
    invert: bool

    def __post_init__(self):
        if (self.source not in FIELDS or self.curve not in CURVES or
                not math.isfinite(self.high - self.low) or self.high <= self.low or
                not 0 <= self.a <= self.b <= 100):
            raise ValueError("Vérifie les bornes d’entrée et la sortie de 0 à 100 %.")

    def sample(self, raw):
        x = min(1., max(0., (raw - self.low) / (self.high - self.low)))
        if self.invert:
            x = 1. - x
        if self.curve == CURVES[1]:
            x = math.expm1(x * math.log(10.)) / 9.
        elif self.curve == CURVES[2]:
            x = math.log1p(9. * x) / math.log(10.)
        return self.a + (self.b - self.a) * x


class World:
    def __init__(self, memory=None):
        self.page = memory if memory is not None else mmap.mmap(-1, 4096, tagname=r"Local\OASIS.GT94.Radio.v1")
        self.last = self.when = 0
        self.values = {}
        self.on = False

    def read(self):
        seq, switch, *values = PACKET.unpack(self.page[:PACKET.size])
        if (seq and seq != self.last and seq % 2 == 0 and
                seq == struct.unpack("<I", self.page[:4])[0] and all(map(math.isfinite, values))):
            self.last, self.when = seq, time.monotonic()
            self.values = dict(zip(FIELDS, values, strict=True))
            if self.values["streets"] < 0:
                del self.values["streets"]
            self.on = switch == 1
        if time.monotonic() - self.when > 1.0:
            self.values, self.on = {}, False
        return self.on, self.values
