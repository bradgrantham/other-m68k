#!/usr/bin/env python3
"""Capture the screens the user's guide shows by running them in the emulator.

sessions.json maps a name to what is typed on the keyboard.  For each session this
writes build/screens/NAME.txt (the console text, trimmed: 53 columns, or 80 after `mode 640`)
and, when the session asks for it, build/shots/NAME.png (the picture the display shows at the
end, 640x480).  The chapters refer
to the sessions by name, so a firmware or program change shows up in the guide at the
next build instead of leaving a stale listing behind.

Session fields:
  keys     text typed on the keyboard (\\n = Enter); default none. It is the emulator's
           --type, so \\p waits half a second, \\<m:DX,DY>, \\<m:+l>, \\<m:-l> and \\<m:wN>
           move the mouse, press and let go of a button and turn the wheel, and \\<+KEY> and
           \\<-KEY> hold a key down and let it go (emu/README.md)
  frames   how long to run, in video frames (60 per second); default 900
  delay    frames to wait before typing; default 350 (the power-on test takes ~250)
  sd       true: fit the guide's SD card (the files in card/) as drive D:
  start    drop the screen lines before the first line that starts with this text
  expect   text that must be somewhere on the screen at the end, or the capture stops with
           an error (for a session whose outcome a firmware change can alter)
  shot     true: also save the picture: the last frame as the emulator shows it
           (--screenshot), so its colors are the emulator's (generated/palette.h), whichever
           page and mode are on
  joy, paddle   passed to the emulator's --joy / --paddle
  audio_in true: a sound plays into the audio input jack (the emulator's --audio-in), three
           notes made here, for a session that records
  serial   text sent into serial port A (\\n = CR), 100 frames after the typing starts

The card also gets two files made here, so that no binary sits in the repository:
SUNSET.BMP (a 320x240 picture for bmpview and sstv) and CHIME.PCM (two seconds of sound
for sdplay).
"""
import json, os, shutil, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
TOP = os.path.normpath(os.path.join(HERE, "..", ".."))
EMU = os.path.join(TOP, "emu", "build", "m68k-emu")
ROM = os.path.join(TOP, "fw", "build", "flash.img")
BUILD = os.path.join(HERE, "build")
W, H = 320, 240


def make_media(dirname):
    """SUNSET.BMP and CHIME.PCM for the card."""
    import math
    from PIL import Image, ImageDraw
    im = Image.new("RGB", (W, H))
    px = im.load()
    for y in range(H):
        t = y / 150.0
        for x in range(W):
            if y < 150:                                 # sky: deep blue down to orange
                px[x, y] = (int(40 + 215 * t), int(30 + 130 * t), int(120 - 80 * t))
            else:                                       # water: the sky again, darker
                u = (y - 150) / 90.0
                ripple = 18 * math.sin(y * 0.9 + x * 0.05)
                px[x, y] = (int(200 - 150 * u + ripple), int(110 - 80 * u + ripple / 2), int(60 + 30 * u))
    d = ImageDraw.Draw(im)
    d.ellipse((200, 96, 260, 156), fill=(255, 236, 170))            # the sun, half set
    d.rectangle((0, 150, W, 152), fill=(60, 30, 40))                # the horizon
    d.polygon([(0, 150), (60, 108), (120, 150)], fill=(40, 26, 50))  # two hills
    d.polygon([(80, 150), (150, 122), (215, 150)], fill=(52, 30, 56))
    for y in range(153, H):                                          # the sun's path on the water
        w = 4 + (y - 153) // 6
        if y % 3:
            d.line((230 - w, y, 230 + w, y), fill=(255, 220, 150))
    im.save(os.path.join(dirname, "SUNSET.BMP"))

    rate, pcm = 15700, bytearray()                      # one sample per video line
    for i, hz in enumerate((523.25, 659.25, 783.99, 1046.5)):       # C E G C, half a second each
        for n in range(rate // 2):
            env = math.exp(-5.0 * n / rate)
            pcm.append(int(128 + 110 * env * math.sin(2 * math.pi * hz * n / rate)))
    open(os.path.join(dirname, "CHIME.PCM"), "wb").write(pcm)


def make_input(path):
    """What plays into the audio input jack while a session records: three notes over and
    over, a little under line level, as a 16-bit WAV (full scale is line level)."""
    import math, struct, wave
    rate = 48000
    w = wave.open(path, "wb"); w.setnchannels(1); w.setsampwidth(2); w.setframerate(rate)
    out = bytearray()
    for i in range(30):                                 # 15 seconds
        hz = (392.0, 493.88, 587.33)[i % 3]             # G B D, half a second each
        for n in range(rate // 2):
            env = min(1.0, n / 200.0) * math.exp(-3.0 * n / rate)
            out += struct.pack("<h", int(23000 * env * math.sin(2 * math.pi * hz * n / rate)))
    w.writeframes(bytes(out)); w.close()


def make_card(path):
    """A small FAT32 card: the card package (`make card` at the top level: the optional
    programs, the guide's listings, its README), the other files in card/, and the picture
    and sound made here.  Names are upper-cased."""
    env = dict(os.environ, PATH=os.environ["PATH"] + ":/sbin:/usr/sbin", MTOOLS_SKIP_CHECK="1")
    if os.path.exists(path):
        os.remove(path)
    with open(path, "wb") as f:
        f.truncate(64 << 20)
    subprocess.run(["mkfs.vfat", "-F", "32", "-n", "GRIFFIN", path], check=True, env=env,
                   stdout=subprocess.DEVNULL)
    made = os.path.join(BUILD, "card-made")
    os.makedirs(made, exist_ok=True)
    make_media(made)
    package = os.path.join(TOP, "build", "card")
    if not os.path.isdir(package):
        sys.exit("screens.py: %s is missing: run `make card` at the top level" % package)
    for d in (package, os.path.join(HERE, "card"), made):
        for name in sorted(os.listdir(d)):
            subprocess.run(["mcopy", "-o", "-i", path, os.path.join(d, name), "::/" + name.upper()],
                           check=True, env=env)


def save_png(ppm, path):
    """The emulator's screenshot is 640x240 (a pixel of the 320-wide mode is two columns);
    each line is doubled so that the picture has the screen's shape."""
    from PIL import Image
    im = Image.open(ppm).convert("RGB")
    if im.size != (W * 2, H):
        sys.exit("screens.py: %s is %dx%d, not %dx%d" % (ppm, im.size[0], im.size[1], W * 2, H))
    im.resize((W * 2, H * 2), Image.NEAREST).save(path)


def run(name, s, card):
    text = os.path.join(BUILD, "screens", name + ".txt")
    cmd = [EMU, "--rom", ROM, "--headless", "--fast", "--no-audio", "--no-stdin",
           "--frames", str(s.get("frames", 900)), "--type-delay", str(s.get("delay", 350)),
           "--text-dump", text]
    if s.get("keys"):
        cmd += ["--type", s["keys"].replace("\n", "\\n")]
    if s.get("sd"):
        mine = os.path.join(BUILD, "card-run.img")      # each session starts from a fresh card
        shutil.copyfile(card, mine)
        cmd += ["--sd", mine]
    if s.get("joy"):
        cmd += ["--joy", s["joy"]]
    if s.get("paddle"):
        cmd += ["--paddle", s["paddle"]]
    if s.get("audio_in"):
        sound = os.path.join(BUILD, "input.wav")
        if not os.path.exists(sound):
            make_input(sound)
        cmd += ["--audio-in", sound]
    if s.get("serial"):
        cmd += ["--serial-type", s["serial"].replace("\n", "\\n"),
                "--serial-type-delay", str(s.get("delay", 350) + 100)]
    ppm = os.path.join(BUILD, "shots", name + ".ppm")
    if s.get("shot"):
        cmd += ["--screenshot", ppm]
    subprocess.run(cmd, check=True, capture_output=True)

    lines = [l.rstrip() for l in open(text, encoding="latin-1").read().split("\n")]
    # With a margin set the dump is the whole page's cells and the text sits in from the left:
    # take the common indent off, so that the screen in the guide starts at its own edge.
    indent = min((len(l) - len(l.lstrip()) for l in lines if l), default=0)
    lines = [l[indent:] for l in lines]
    if "start" in s:
        hits = [i for i, l in enumerate(lines) if l.startswith(s["start"])]
        if not hits:
            sys.exit("screens.py: session %s: no screen line starts with %r" % (name, s["start"]))
        lines = lines[hits[0]:]
    if "expect" in s and not any(s["expect"] in l for l in lines):
        sys.exit("screens.py: session %s: %r is not on the screen" % (name, s["expect"]))
    while lines and not lines[-1]:
        lines.pop()
    while lines and not lines[0]:
        lines.pop(0)
    open(text, "w").write("\n".join(lines) + "\n")

    if s.get("shot"):
        save_png(ppm, os.path.join(BUILD, "shots", name + ".png"))
        os.remove(ppm)


def main():
    sessions = json.load(open(os.path.join(HERE, "sessions.json")))
    for d in ("screens", "shots"):
        os.makedirs(os.path.join(BUILD, d), exist_ok=True)
    for f in (EMU, ROM):
        if not os.path.exists(f):
            sys.exit("screens.py: %s is missing: run `make emu flash` at the top level" % f)
    card = os.path.join(BUILD, "card.img")
    make_card(card)
    only = sys.argv[1:]
    for name, s in sessions.items():
        if name.startswith("_") or (only and name not in only):
            continue
        run(name, s, card)
        print("screens.py:", name)


if __name__ == "__main__":
    main()
