"""WinMM SysEx pair. Runs only in the editor, outside the XR and audio threads."""
import ctypes as c
from collections import deque

HEADER = b"\xf0\x7dOAS1"
U32, PTR = c.c_uint32, c.c_void_p


class Header(c.Structure):
    _fields_ = [
        ("data", PTR), ("size", U32), ("recorded", U32), ("user", PTR),
        ("flags", U32), ("next", PTR), ("reserved", PTR), ("offset", U32),
        ("padding", PTR * 8)
    ]

    def __init__(self, data=None):
        super().__init__()
        self.buf = c.create_string_buffer(2048 if data is None else data)
        self.data = c.addressof(self.buf)
        self.size = len(self.buf) if data is None else len(data)
        self.recorded = 0 if data is None else self.size


def check(code):
    if code:
        raise OSError(f"WinMM {code} · vérifie les ports MIDI et les autres instances de FL.")


class Ports:
    def __init__(self):
        self.mm = c.WinDLL("winmm")
        self.rx, self.tx = PTR(), PTR()
        self.inputs, self.outputs = deque(), deque()
        try:
            for direction, port, name, size in (
                ("In", self.rx, "FL To OASIS", 76), ("Out", self.tx, "OASIS To FL", 84)
            ):
                prefix = "midi" + direction
                for i in range(getattr(self.mm, prefix + "GetNumDevs")()):
                    caps = c.create_string_buffer(size)
                    if getattr(self.mm, prefix + "GetDevCapsW")(i, caps, size):
                        continue
                    if c.wstring_at(c.addressof(caps) + 8) == name:
                        check(getattr(self.mm, prefix + "Open")(c.byref(port), i, 0, 0, 0))
                        break
                else:
                    raise OSError(f"Port absent · crée « {name} » dans loopMIDI.")
            for _ in range(256):
                h = Header()
                check(self.mm.midiInPrepareHeader(self.rx, c.byref(h), c.sizeof(h)))
                self.inputs.append(h)
                check(self.mm.midiInAddBuffer(self.rx, c.byref(h), c.sizeof(h)))
            check(self.mm.midiInStart(self.rx))
        except Exception:
            self.close()
            raise

    def send(self, command, token, *fields):
        data = HEADER + "|".join((command, token, *fields)).encode("ascii") + b"\xf7"
        if len(data) > 2048 or len(self.outputs) > 64:
            raise OSError("Port MIDI saturé")
        h = Header(data)
        check(self.mm.midiOutPrepareHeader(self.tx, c.byref(h), c.sizeof(h)))
        self.outputs.append(h)
        check(self.mm.midiOutLongMsg(self.tx, c.byref(h), c.sizeof(h)))

    def poll(self):
        while self.outputs and self.outputs[0].flags & 1:
            h = self.outputs[0]
            check(self.mm.midiOutUnprepareHeader(self.tx, c.byref(h), c.sizeof(h)))
            self.outputs.popleft()
        for _ in range(len(self.inputs)):
            h = self.inputs[0]
            if not h.flags & 1:
                break
            block = h.buf.raw[:h.recorded]
            h.recorded = 0
            self.inputs.rotate(-1)
            check(self.mm.midiInAddBuffer(self.rx, c.byref(h), c.sizeof(h)))
            if block.startswith(HEADER) and block[-1:] == b"\xf7":
                yield block[len(HEADER):-1].decode("ascii").split("|")

    def close(self):
        for prefix, handle, buffers in (("midiIn", self.rx, self.inputs), ("midiOut", self.tx, self.outputs)):
            if handle.value:
                getattr(self.mm, prefix + "Reset")(handle)
                for h in buffers:
                    getattr(self.mm, prefix + "UnprepareHeader")(handle, c.byref(h), c.sizeof(h))
                getattr(self.mm, prefix + "Close")(handle)
                handle.value = None
