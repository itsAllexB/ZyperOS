"""The folder a core's own way of opening games starts in, RUN's browse=, end
to end against the stub core. A core with a menu of its own that opens games
(the PSP's, in PPSSPP) asks the frontend where its games are with
RETRO_ENVIRONMENT_GET_FILE_BROWSER_START_DIRECTORY as a game starts; the
launcher names the folder on RUN for the entry that needs it.

  - with browse=, the core is answered that folder;
  - the next game, started without it in the same Diatom, is not answered at
    all, as before the key: the folder is one game's, never the last one's;
  - a game started without it in a Diatom that never had one is not answered.

The stub writes what it was answered to STUBCORE_BROWSE_LOG, a line for each
game it loads. Needs build/desktop (diatom and stubcore.so) and SKIPS without
it, as check-proto does. SDL's dummy drivers: no window, no sound.

    python3 test/browsedir.py
"""
import os, socket, subprocess, sys, tempfile, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BIN = f"{ROOT}/build/desktop/diatom"
STUB = f"{ROOT}/build/desktop/stubcore.so"
if not (os.path.exists(BIN) and os.path.exists(STUB)):
    print("skipped: no build/desktop/diatom and stubcore.so (make; make stub)")
    sys.exit(0)

TMP = tempfile.mkdtemp(prefix="diatom-browsedir-")
SAVE = f"{TMP}/Saves"
GAMES = f"{TMP}/Roms/A Shelf"
for d in (SAVE, GAMES):
    os.makedirs(d, exist_ok=True)
ROM = f"{GAMES}/Moss Knight.gb"
open(ROM, "wb").write(b"\0" * 32768)
LOG = f"{TMP}/browse.log"
fails = []


def check(name, ok, got=None):
    print(("  ok   " if ok else "  FAIL ") + name + ("" if ok else f"\n         got  {got}"))
    if not ok:
        fails.append(name)


def diatom(runs):
    """One Diatom and a game for each of `runs`, RUN's extra keys, each run
    until RUNNING and stopped; what the stub was answered, a line a game"""
    sock = f"{TMP}/d.sock"
    for f in (sock, LOG):
        if os.path.exists(f):
            os.unlink(f)
    p = subprocess.Popen([BIN, "--socket", sock, "--save", SAVE, "--system", TMP],
                         env=dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_RENDER_DRIVER="software",
                                  SDL_AUDIODRIVER="dummy", STUBCORE_BROWSE_LOG=LOG),
                         stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    end = time.time() + 30
    while not os.path.exists(sock) and time.time() < end:
        time.sleep(0.05)
    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    s.connect(sock)
    s.settimeout(0.05)
    buf = b""

    def until(word, seconds=30):
        nonlocal buf
        end = time.time() + seconds
        while time.time() < end:
            while b"\n" in buf:
                l, buf = buf.split(b"\n", 1)
                if l.decode().startswith(word):
                    return True
            try:
                d = s.recv(65536)
                if not d:
                    return False
                buf += d
            except socket.timeout:
                pass
        return False

    until("READY")
    for keys in runs:
        s.sendall((f"RUN\tcore={STUB}\trom={ROM}" + keys + "\n").encode())
        until("RUNNING")
        s.sendall(b"STOP\n")
        until("EXIT")
    s.sendall(b"QUIT\n")
    try:
        p.wait(30)
    except subprocess.TimeoutExpired:
        p.kill()
    return open(LOG).read().split("\n")[:-1] if os.path.exists(LOG) else []


print("the folder a core's own way of opening games starts in (RUN's browse=):")
got = diatom([f"\tbrowse={GAMES}", ""])
check("with browse=, the core is answered that folder",
      got[:1] == [f"browse={GAMES}"], got)
check("the next game, without it, is not answered: the folder was one game's",
      got[1:] == ["browse-unanswered"], got)
got = diatom([""])
check("a game without it is not answered, as before the key", got == ["browse-unanswered"], got)

if fails:
    print(f"\n{len(fails)} failed")
    sys.exit(1)
print("\nall passed")
