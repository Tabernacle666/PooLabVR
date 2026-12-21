# name=OASIS GT94
# FL Studio MIDI scripting API 38+. Only the controller script runs inside FL.
import arrangement
import device
import general
import mixer
import patterns
import plugins
import time
import transport

HEADER = b"\xf0\x7dOAS1"
catalog = []
originals = {}
last_values = {}
session = ""
owns_playback = False
heartbeat = 0.0
ack = 0.0
loading = False


def reply(*parts):
    data = "|".join(str(x) for x in parts).encode("ascii")
    device.midiOutSysex(HEADER + data + b"\xf7")


def encode(name):
    return str(name)[:64].encode("utf-8").hex()


def identify(track, slot):
    if not plugins.isValid(track, slot):
        return None
    native = plugins.getPluginName(track, slot)
    key = "".join(ch for ch in native.lower() if ch.isalnum())
    if key not in ("fruitypeakcontroller", "fruityxycontroller", "fruityxyzcontroller",
                   "peakcontroller", "xycontroller", "xyzcontroller"):
        return None
    return native, plugins.getPluginName(track, slot, 1)


def scan():
    catalog.clear()
    title = general.getProjectTitle() if general.getVersion() >= 38 else ""
    reply("BEGIN", session, encode(title))
    for track in range(mixer.trackCount() - 1):
        for slot in range(10):
            plugin = identify(track, slot)
            if plugin is None:
                continue
            for index in range(plugins.getParamCount(track, slot)):
                label = plugins.getParamName(index, track, slot)
                if not label:
                    continue
                number = len(catalog)
                catalog.append((track, slot, index, plugin, label))
                reply("PARAM", session, number, track, slot, index, encode(plugin[0]),
                      encode(plugin[1]), encode(label))
    reply("END", session, len(catalog))


def current(number):
    track, slot, index, plugin, label = catalog[number]
    if (identify(track, slot) != plugin or
            plugins.getParamName(index, track, slot) != label):
        raise ValueError("SCAN")
    return index, track, slot


def restore(number):
    value = originals.pop(number)
    last = last_values.pop(number, None)
    if not loading and not transport.isRecording() and last is not None:
        try:
            dest = current(number)
            # Preserve edits the composer made since our last write.
            if abs(plugins.getParamValue(*dest) - last) < .0002:
                plugins.setParamValue(value, *dest)
        except Exception as error:
            print("OASIS restore", error)


def release():
    global owns_playback
    if owns_playback and transport.isPlaying() and not transport.isRecording():
        transport.stop()
    owns_playback = False
    for number in list(originals):
        restore(number)


def loop_start():
    # FL owns the clock. Never seek or re-fire notes per frame or per bar.
    if not transport.getLoopMode():
        if patterns.getPatternLength(patterns.patternNumber()) == 4:
            return 0
    else:
        first, end = arrangement.selectionStart(), arrangement.selectionEnd()
        ticks = 4 * general.getRecPPQ()
        if first >= 0 and end - first == ticks:
            return first
        if end <= first and transport.getSongLength(2) == ticks:
            return 0
    raise ValueError("BAR")


def drive(values):
    global owns_playback, ack
    if transport.isRecording():
        raise ValueError("REC")
    if not owns_playback and transport.isPlaying():
        raise ValueError("BUSY")
    if owns_playback and not transport.isPlaying():
        raise ValueError("STOP")
    if not owns_playback:
        start = loop_start()
    active = set()
    for field in values:
        number, word = map(int, field.split("="))
        if not (0 <= number < len(catalog) and 0 <= word <= 16383):
            raise ValueError("SCAN")
        active.add(number)
        dest = current(number)
        value = word / 16383.0
        if number not in originals:
            originals[number] = plugins.getParamValue(*dest)
        if last_values.get(number) != value:
            plugins.setParamValue(value, *dest)
            last_values[number] = value
    for number in list(originals):
        if number not in active:
            restore(number)
    if not owns_playback:
        if transport.getLoopMode():
            transport.setSongPos(start, 2)
        else:
            transport.setSongPos(0.0)
        transport.start()
        owns_playback = True
        ack = 0.
    if heartbeat - ack > .5:
        ack = heartbeat
        reply("ON", session)


def OnSysEx(event):
    global session, heartbeat
    data = bytes(event.sysex)
    if not data.startswith(HEADER) or data[-1:] != b"\xf7":
        return
    event.handled = True
    try:
        command, token, *args = data[len(HEADER):-1].decode("ascii").split("|")
        if loading or not token:
            return
        if command == "SCAN":
            release()
            session = token
            scan()
        elif token == session:
            if command == "OFF":
                release()
                reply("OFF", token)
            elif command == "PLAY":
                heartbeat = time.monotonic()
                drive(args)
    except Exception as error:
        print("OASIS", error)
        token = session
        session = ""
        release()
        code = str(error)
        reply("ERROR", token, code if code in ("BAR","REC","SCAN","BUSY","STOP") else "API")


def OnIdle():
    if owns_playback and time.monotonic() - heartbeat > 2.0:
        release()
        reply("ERROR", session, "LINK")


def OnProjectLoad(status):
    global session, loading, owns_playback
    if status == 0 or status >= 100:
        loading = status == 0
        owns_playback = False
        originals.clear()
        last_values.clear()
        catalog.clear()
        if session:
            reply("ERROR", session, "PROJECT")
        session = ""


def OnDeInit():
    release()
