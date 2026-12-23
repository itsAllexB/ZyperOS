#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""bridge.py: the computer's end of the tuning rig (tools/tune/README.md).

    bridge.py serve --host ADDRESS      the page, driving the handheld
    bridge.py serve --simulate          the page alone, with made-up meters
    bridge.py push --host ADDRESS       build/'s programs onto the card
    bridge.py on|off|status --host ADDRESS    tune.sh on the handheld
    bridge.py profile --preset NAME [--out FILE]
                                        a preset as a speaker profile's text
    bridge.py install --host ADDRESS --profile FILE
                                        the programs and the profile onto the
                                        card, and the tuning on at every start
    bridge.py uninstall --host ADDRESS  and not at any start any more

`serve` opens http://127.0.0.1:8765 and holds one SSH session to the
handheld, running `tune.sh serve` (zytune): each change on the page is one
line down the session, and the meters come up it 20 times a second. Nothing
listens on the handheld; the page listens on this computer alone.

The address is Developer Mode's (MENU > Developer Mode shows it): the cable's
or, with SSH over Wi-Fi on, the network's. A key signs in (--key, or the SSH
agent's): the bridge never asks for a password.

A profile is one handheld's tuning as text (src/eqtune_profile.h): what a
preset becomes once it is the tuning to live with, and to send upstream.
`install` puts it on the card as speaker.tune and has tune.sh run it at
every start (tune.sh says how); the handheld is restarted by hand after.

Only Python's own library. Presets are JSON files beside this script, in
presets/.
"""
import argparse
import json
import math
import random
import re
import shutil
import subprocess
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import unquote

HERE = Path(__file__).resolve().parent
BANDS = 8
TYPES = ["off", "peak", "loshelf", "hishelf", "hipass", "lopass", "notch"]
REMOTE_DIR = "/mnt/SDCARD/Developer/tune"

# src/eqtune.h's tune_params, field by field, in tune_to_nums's order:
# (name, low, high, default); None for a switch
FIELDS = [
    ("on", None, None, 0), ("pre_db", -24, 24, 0), ("eq_on", None, None, 1),
    ("comp_on", None, None, 0), ("thresh_db", -60, 0, -18), ("ratio", 1, 20, 3),
    ("knee_db", 0, 24, 6), ("attack_ms", 0.1, 200, 10), ("release_ms", 5, 2000, 150),
    ("makeup_db", -12, 24, 0), ("rms", None, None, 0), ("mix", 0, 1, 1),
    ("lim_on", None, None, 1), ("ceil_db", -12, 0, -1),
]
BAND_FREQS = [80, 160, 315, 630, 1250, 2500, 5000, 10000]


def defaults():
    p = {name: d for name, _, _, d in FIELDS}
    p["bands"] = [{"type": 0, "freq": f, "gain": 0.0, "q": 1.0} for f in BAND_FREQS]
    return p


def num(v, lo, hi, d):
    try:
        v = float(v)
    except (TypeError, ValueError):
        return float(d)
    if v != v:
        return float(d)
    return min(max(v, lo), hi)


def clean(raw):
    """Anything a page or a preset file gives, as settings the chain takes."""
    raw = raw if isinstance(raw, dict) else {}
    p = {}
    for name, lo, hi, d in FIELDS:
        v = raw.get(name, d)
        p[name] = (1 if v else 0) if lo is None else num(v, lo, hi, d)
    bands = raw.get("bands")
    bands = bands if isinstance(bands, list) else []
    p["bands"] = []
    for i in range(BANDS):
        b = bands[i] if i < len(bands) and isinstance(bands[i], dict) else {}
        t = b.get("type", 0)
        if isinstance(t, str):
            t = TYPES.index(t) if t in TYPES else 0
        t = int(t) if isinstance(t, (int, float)) and 0 <= int(t) < len(TYPES) else 0
        p["bands"].append({
            "type": t,
            "freq": num(b.get("freq"), 20, 20000, BAND_FREQS[i]),
            "gain": num(b.get("gain"), -18, 18, 0),
            "q": num(b.get("q"), 0.1, 20, 1),
        })
    return p


def to_line(p):
    nums = [p[name] for name, _, _, _ in FIELDS]
    for b in p["bands"]:
        nums += [b["type"], b["freq"], b["gain"], b["q"]]
    return "P " + " ".join(format(float(n), ".9g") for n in nums) + "\n"


def from_line(words):
    if len(words) != len(FIELDS) + 4 * BANDS:
        return None
    try:
        n = [float(w) for w in words]
    except ValueError:
        return None
    raw = {name: n[i] for i, (name, _, _, _) in enumerate(FIELDS)}
    at = len(FIELDS)
    raw["bands"] = [{"type": int(n[at + 4 * b]), "freq": n[at + 4 * b + 1],
                     "gain": n[at + 4 * b + 2], "q": n[at + 4 * b + 3]} for b in range(BANDS)]
    return clean(raw)


def to_profile(p, name):
    """src/eqtune_profile.h's tune_profile_print: the settings as a profile."""
    def n(v):
        return format(float(v), ".7g")

    def sw(v):
        return "on" if v else "off"
    out = ["profile 1"]
    if name:
        out.append("name " + name)
    out += ["trim " + n(p["pre_db"]), "eq " + sw(p["eq_on"])]
    out += ["band %s %s %s %s" % (TYPES[b["type"]], n(b["freq"]), n(b["gain"]), n(b["q"]))
            for b in p["bands"] if b["type"]]
    out += ["comp " + sw(p["comp_on"]), "threshold " + n(p["thresh_db"]), "ratio " + n(p["ratio"]),
            "knee " + n(p["knee_db"]), "attack " + n(p["attack_ms"]), "release " + n(p["release_ms"]),
            "makeup " + n(p["makeup_db"]), "detector " + ("rms" if p["rms"] else "peak"),
            "mix " + n(p["mix"]), "limiter " + sw(p["lim_on"]), "ceiling " + n(p["ceil_db"])]
    return "\n".join(out) + "\n"


def ssh_base(a):
    ssh = shutil.which("ssh")
    if not ssh:
        sys.exit("bridge.py: no ssh on this computer")
    cmd = [ssh, "-o", "BatchMode=yes", "-o", "ConnectTimeout=8",
           "-o", "StrictHostKeyChecking=accept-new", "-o", "ServerAliveInterval=5",
           "-p", str(a.port)]
    if a.key:
        cmd += ["-i", a.key]
    for o in a.ssh_opt or []:
        cmd += ["-o", o]
    return cmd


class Link:
    """What the page talks to: the settings, the meters, and whether it is there."""

    mode = "none"
    target = ""

    def __init__(self):
        self.lock = threading.Lock()
        self.params = defaults()
        self.connected = False
        self.error = ""
        self.meters = {"beat": 0, "rate": 0, "in": -120.0, "out": -120.0, "gr": 0.0, "lim": 0.0, "hold": 0}
        self.beat_at = 0.0
        self.sent = False       # this session set something: ours, on a new connection

    def state(self):
        with self.lock:
            m = dict(self.meters)
            m["alive"] = self.connected and time.monotonic() - self.beat_at < 0.6
            return {"mode": self.mode, "target": self.target, "connected": self.connected,
                    "error": self.error, "meters": m}

    def set(self, p):
        with self.lock:
            self.params = p
            self.sent = True
        self.push(p)

    def push(self, p):
        pass


class DeviceLink(Link):
    mode = "device"

    def __init__(self, a):
        super().__init__()
        self.target = a.host
        self.cmd = ssh_base(a) + ["root@" + a.host, "sh " + a.remote_dir + "/tune.sh serve"]
        self.proc = None
        threading.Thread(target=self.run, daemon=True).start()

    def push(self, p):
        proc = self.proc
        if not proc or proc.poll() is not None:
            return
        try:
            proc.stdin.write(to_line(p))
            proc.stdin.flush()
        except (OSError, ValueError):
            pass

    def errors(self, proc):
        for line in proc.stderr:
            line = line.strip()
            if line:
                with self.lock:
                    self.error = line

    def run(self):
        # The session, held: when it ends (the launcher's restart ends
        # Developer Mode's sessions, a cable comes out) it is opened again
        while True:
            try:
                proc = subprocess.Popen(self.cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                        stderr=subprocess.PIPE, text=True, bufsize=1)
            except OSError as e:
                with self.lock:
                    self.error = str(e)
                time.sleep(3)
                continue
            self.proc = proc
            threading.Thread(target=self.errors, args=(proc,), daemon=True).start()
            last = 0
            for line in proc.stdout:
                w = line.split()
                if not w:
                    continue
                if w[0] == "H":
                    with self.lock:
                        self.connected = True
                        self.error = ""
                        ours = self.params if self.sent else None
                    if ours:
                        self.push(ours)
                elif w[0] == "P":
                    p = from_line(w[1:])
                    with self.lock:
                        if p and not self.sent:
                            self.params = p
                elif w[0] == "M" and len(w) in (7, 8):
                    # the eighth, the hold, is zytune's since its `watch`
                    try:
                        beat, rate = int(w[1]), int(w[2])
                        vals = [float(x) for x in w[3:7]]
                        hold = int(w[7]) if len(w) == 8 else 0
                    except ValueError:
                        continue
                    with self.lock:
                        if beat != last:
                            self.beat_at = time.monotonic()
                        last = beat
                        self.meters = {"beat": beat, "rate": rate, "in": vals[0], "out": vals[1],
                                       "gr": vals[2], "lim": vals[3], "hold": hold}
                elif w[0] == "E":
                    with self.lock:
                        self.error = "handheld: " + " ".join(w[1:])
            proc.wait()
            with self.lock:
                self.connected = False
                if not self.error:
                    self.error = "the SSH session ended (exit %s)" % proc.returncode
            time.sleep(2)


def curve(x, thresh, ratio, knee):
    """eqtune.h's tune_curve: the reduction, dB, at a level of x dB."""
    over, slope = x - thresh, 1 - 1 / ratio
    if 2 * over >= knee:
        return slope * over if over > 0 else 0.0
    if 2 * over > -knee:
        k = over + knee / 2
        return slope * k * k / (2 * knee)
    return 0.0


class SimLink(Link):
    """No handheld: meters made up from the settings, so the page can be tried."""

    mode = "simulated"
    target = "no handheld"

    def __init__(self):
        super().__init__()
        self.connected = True
        threading.Thread(target=self.run, daemon=True).start()

    def run(self):
        gr, beat, t = 0.0, 0, 0.0
        while True:
            time.sleep(0.05)
            t += 0.05
            with self.lock:
                p = self.params
            level = -15 + 7 * math.sin(t * 0.9) + 4 * math.sin(t * 5.3) + random.uniform(-1.5, 1.5)
            out, lim = level, 0.0
            if p["on"]:
                x = level + p["pre_db"]
                want = curve(x, p["thresh_db"], p["ratio"], p["knee_db"]) if p["comp_on"] else 0.0
                tau = p["attack_ms"] if want > gr else p["release_ms"]
                gr += (1 - math.exp(-50.0 / tau)) * (want - gr)
                out = x + p["mix"] * ((p["makeup_db"] if p["comp_on"] else 0) - gr)
                if p["lim_on"] and out > p["ceil_db"]:
                    lim, out = out - p["ceil_db"], p["ceil_db"]
            else:
                gr = 0.0
            beat += 2
            with self.lock:
                self.beat_at = time.monotonic()
                self.meters = {"beat": beat, "rate": 48000, "in": round(level, 1), "out": round(out, 1),
                               "gr": round(gr, 2), "lim": round(lim, 2), "hold": 0}


NAME = re.compile(r"^[A-Za-z0-9][A-Za-z0-9 _.-]{0,47}$")


def make_handler(link, presets, port):
    hosts = {"127.0.0.1:%d" % port, "localhost:%d" % port}
    origins = {"http://" + h for h in hosts}

    class Handler(BaseHTTPRequestHandler):
        server_version = "zytune-bridge"

        def log_message(self, *a):
            pass

        def reply(self, code, body, kind="application/json"):
            data = body if isinstance(body, bytes) else json.dumps(body).encode()
            self.send_response(code)
            self.send_header("Content-Type", kind)
            self.send_header("Content-Length", str(len(data)))
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            self.wfile.write(data)

        def ours(self, write):
            # This computer's own page alone: another site's script, or a
            # name pointed at 127.0.0.1, is turned away
            if self.headers.get("Host") not in hosts:
                return False
            origin = self.headers.get("Origin")
            if write and origin is not None and origin not in origins:
                return False
            return True

        def body(self):
            n = int(self.headers.get("Content-Length") or 0)
            if n <= 0 or n > 65536:
                return None
            try:
                return json.loads(self.rfile.read(n))
            except ValueError:
                return None

        def preset(self):
            name = self.path[len("/api/presets/"):]
            name = unquote(name)
            return presets / (name + ".json") if NAME.match(name) else None

        def do_GET(self):
            if not self.ours(False):
                return self.reply(403, {"error": "not this computer's page"})
            if self.path in ("/", "/index.html"):
                return self.reply(200, (HERE / "ui" / "index.html").read_bytes(), "text/html; charset=utf-8")
            if self.path == "/api/state":
                s = link.state()
                with link.lock:
                    s["params"] = link.params
                return self.reply(200, s)
            if self.path == "/api/meters":
                return self.reply(200, link.state())
            if self.path == "/api/presets":
                names = sorted(f.stem for f in presets.glob("*.json")) if presets.is_dir() else []
                return self.reply(200, {"presets": names})
            if self.path.startswith("/api/presets/"):
                f = self.preset()
                if not f or not f.is_file():
                    return self.reply(404, {"error": "no such preset"})
                try:
                    return self.reply(200, clean(json.loads(f.read_text())))
                except ValueError:
                    return self.reply(404, {"error": "not a preset"})
            self.reply(404, {"error": "no such page"})

        def do_POST(self):
            if not self.ours(True):
                return self.reply(403, {"error": "not this computer's page"})
            if self.path == "/api/params":
                raw = self.body()
                if raw is None:
                    return self.reply(400, {"error": "not settings"})
                p = clean(raw)
                link.set(p)
                return self.reply(200, {"ok": True})
            if self.path == "/api/profile":
                raw = self.body()
                name = raw.get("name") if isinstance(raw, dict) else None
                if not isinstance(name, str) or not NAME.match(name):
                    return self.reply(400, {"error": "a profile's name is letters, digits, spaces, - _ ."})
                return self.reply(200, to_profile(clean(raw.get("params")), name).encode(), "text/plain; charset=utf-8")
            if self.path.startswith("/api/presets/"):
                f, raw = self.preset(), self.body()
                if not f or raw is None:
                    return self.reply(400, {"error": "a preset's name is letters, digits, spaces, - _ ."})
                presets.mkdir(parents=True, exist_ok=True)
                f.write_text(json.dumps(clean(raw), indent=1) + "\n")
                return self.reply(200, {"ok": True})
            self.reply(404, {"error": "no such page"})

        def do_DELETE(self):
            if not self.ours(True):
                return self.reply(403, {"error": "not this computer's page"})
            f = self.preset() if self.path.startswith("/api/presets/") else None
            if not f or not f.is_file():
                return self.reply(404, {"error": "no such preset"})
            f.unlink()
            self.reply(200, {"ok": True})

    return Handler


def serve(a):
    link = SimLink() if a.simulate else DeviceLink(a)
    presets = Path(a.presets) if a.presets else HERE / "presets"
    srv = ThreadingHTTPServer(("127.0.0.1", a.listen), make_handler(link, presets, a.listen))
    print("bridge.py: http://127.0.0.1:%d (%s: %s)" % (a.listen, link.mode, link.target), flush=True)
    try:
        srv.serve_forever()
    except KeyboardInterrupt:
        pass


def remote(a, command):
    return subprocess.call(ssh_base(a) + ["root@" + a.host, command])


def push(a, more=()):
    build = Path(a.build) if a.build else HERE / "build"
    files = [build / "zytune", build / "zyperos_tune.so", HERE / "tune.sh"] + list(more)
    missing = [str(f) for f in files if not f.is_file()]
    if missing:
        sys.exit("bridge.py: not built yet (tools/tune/build.sh): " + ", ".join(missing))
    if remote(a, "mkdir -p " + a.remote_dir) != 0:
        sys.exit("bridge.py: could not reach the handheld")
    # Each file down an SSH session of its own, into a name beside its own
    # and then renamed over it, so a copy cut short leaves the file there
    # was. Not scp: no SFTP server runs on the handheld (docs/building.md),
    # and scp's older protocol sends a Windows path as the file's name.
    for f in files:
        to = "%s/%s" % (a.remote_dir, f.name)
        with open(f, "rb") as data:
            code = subprocess.call(ssh_base(a) + ["root@" + a.host, "cat > '%s.new' && mv '%s.new' '%s'" % (to, to, to)],
                                   stdin=data)
        if code != 0:
            print("bridge.py: could not copy " + f.name, file=sys.stderr)
            return code
    print("bridge.py: on the card, in " + a.remote_dir)
    return 0


def profile(a):
    presets = Path(a.presets) if a.presets else HERE / "presets"
    f = presets / (a.preset + ".json")
    if not NAME.match(a.preset) or not f.is_file():
        sys.exit("bridge.py: no preset named %r in %s" % (a.preset, presets))
    text = to_profile(clean(json.loads(f.read_text())), a.name or a.preset)
    if a.out:
        Path(a.out).write_text(text, newline="\n")
        print("bridge.py: " + a.out)
    else:
        sys.stdout.write(text)


def install(a):
    src = Path(a.profile)
    if not src.is_file():
        sys.exit("bridge.py: no profile at " + a.profile)
    # On the card it is speaker.tune, whatever it is named here: a copy
    # under that name goes with the programs
    stage = HERE / "build" / "speaker.tune"
    stage.parent.mkdir(parents=True, exist_ok=True)
    stage.write_bytes(src.read_bytes().replace(b"\r\n", b"\n"))
    code = push(a, [stage])
    if code != 0:
        return code
    return remote(a, "sh %s/tune.sh install" % a.remote_dir)


def main():
    ap = argparse.ArgumentParser(description="The tuning rig's bridge (tools/tune/README.md)")
    ap.add_argument("what", nargs="?", default="serve", choices=["serve", "push", "on", "off", "status", "profile", "install", "uninstall"])
    ap.add_argument("--host", help="the handheld's address (MENU > Developer Mode)")
    ap.add_argument("--port", type=int, default=22)
    ap.add_argument("--key", help="the private key that signs in (else the SSH agent's)")
    ap.add_argument("--ssh-opt", action="append", metavar="OPTION=VALUE", help="one more ssh -o option")
    ap.add_argument("--remote-dir", default=REMOTE_DIR, help="where the rig is on the card")
    ap.add_argument("--listen", type=int, default=8765, help="the page's port on this computer")
    ap.add_argument("--presets", help="the presets' folder (tools/tune/presets)")
    ap.add_argument("--build", help="where build.sh put the programs (tools/tune/build)")
    ap.add_argument("--simulate", action="store_true", help="no handheld: made-up meters")
    ap.add_argument("--force", action="store_true", help="on/off even with a game open")
    ap.add_argument("--preset", help="profile: the preset to write as one")
    ap.add_argument("--name", help="profile: its name line (else the preset's name)")
    ap.add_argument("--out", help="profile: the file to write (else printed)")
    ap.add_argument("--profile", help="install: the profile that becomes the card's speaker.tune")
    a = ap.parse_args()
    if a.what == "profile":
        if not a.preset:
            ap.error("profile --preset NAME")
        return profile(a)
    if not a.host and not (a.what == "serve" and a.simulate):
        ap.error("--host ADDRESS (or serve --simulate)")
    if a.what == "serve":
        return serve(a)
    if a.what == "push":
        return sys.exit(push(a))
    if a.what == "install":
        if not a.profile:
            ap.error("install --profile FILE")
        return sys.exit(install(a))
    tail = " --force" if a.force and a.what != "status" else ""
    sys.exit(remote(a, "sh %s/tune.sh %s%s" % (a.remote_dir, a.what, tail)))


if __name__ == "__main__":
    main()
