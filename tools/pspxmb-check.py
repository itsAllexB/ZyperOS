#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-pspxmb's launcher half: the XMB on the PSP shelf (src/pspxmb.h), the
real launcher (build-native/zyperos) on a made-up card, headless.

The card has the PSP shelf with two games and, for the second part, a
stand-in for the PSP firmware's menu program where PPSSPP keeps it
(Saves/PSP/NAND/flash0/vsh/module/vshmain.prx: made-up bytes, never Sony's).

  - without that file the shelf draws its two games and no XMB, and nothing
    starts as the XMB;
  - with it the shelf draws XMB first, then the games, and the shelf's MENU
    still counts two games;
  - A on it sends Diatom (a stand-in on the resident's socket, which keeps
    every line) a RUN whose game is the firmware's file, on the shelf's
    core, with browse= the shelf's folder;
  - A on a game beside it sends that game's file and no browse=;
  - Delete Game on it, walked in desk mode's dummy window over its control
    socket (tools/deskwalk.py), says it stays, asks nothing and deletes
    nothing;
  - the in-game menu over it has no Save, Load or Quick Slot row, PPSSPP
    keeping no state in the XMB, and over a game beside it has the three.

    make check-pspxmb
"""
import importlib.machinery
import importlib.util
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BIN = ROOT / 'build-native/zyperos'
STATUS = '12:00 24h wifi=3 bt batt=82'
GAMES = ['Lumines.iso', 'Wipeout Pulse.iso']
PROGRAM = 'Saves/PSP/NAND/flash0/vsh/module/vshmain.prx'
fails = []


def check(ok, what):
    print(f'  {"ok  " if ok else "FAIL"} {what}')
    if not ok:
        fails.append(what)


def module(name, path):
    loader = importlib.machinery.SourceFileLoader(name, str(path))
    spec = importlib.util.spec_from_loader(name, loader)
    mod = importlib.util.module_from_spec(spec)
    loader.exec_module(mod)
    return mod


def make_card(base):
    root = base / 'ZyperOS'
    for d in (root / 'cores', base / 'Roms', base / 'userdata', base / 'shared', base / 'Saves', base / 'Bios',
              base / 'flags'):
        d.mkdir(parents=True)
    row = [l for l in (ROOT / 'config/systems.cfg').read_text().splitlines()
           if l.startswith('sys|') and l.split('|')[4] == 'PSP']
    assert len(row) == 1, row
    (root / 'systems.cfg').write_text(row[0] + '\n')
    (root / 'system-icons').symlink_to(ROOT / 'res/system-icons', target_is_directory=True)
    folder = base / 'Roms' / row[0].split('|')[2]
    folder.mkdir()
    for g in GAMES:
        (folder / g).write_bytes(bytes(4096))        # a disc image's first sectors, of nothing
    (root / 'cores' / f'{row[0].split("|")[3]}_libretro.so').write_bytes(b'stand-in')
    env = os.environ | {'ZYPEROS_HEADLESS': '1', 'SDL_VIDEODRIVER': 'dummy', 'SDL_AUDIODRIVER': 'dummy',
                        'SDL_RENDER_DRIVER': 'software', 'ZYPEROS_ROOT': str(root),
                        'ZYPEROS_CARD': str(base), 'ZYPEROS_ROMS': str(base / 'Roms'),
                        'ZYPEROS_USERDATA': str(base / 'userdata'), 'ZYPEROS_SHARED': str(base / 'shared'),
                        'ZYPEROS_WEB': str(base), 'ZYPEROS_FONT': str(ROOT / 'res/fonts/menu.ttf'),
                        'ZYPEROS_FLAG_DIR': str(base / 'flags'), 'ZYPEROS_CTL_DIR': str(base / 'ctl')}
    for k in ('ZYPEROS_AUTOLAUNCH', 'ZYPEROS_DESK_SOCK', 'ZYPEROS_DESK_FORCE'):
        env.pop(k, None)
    run(env, '--shot', str(base / 'first.png'), '--screen', 'systems', '--status', STATUS)
    run(env, '--set', 'tour.done=1')
    return env, folder


def run(env, *args, extra=None):
    r = subprocess.run([str(BIN), *args], env=env | (extra or {}), cwd=ROOT, capture_output=True, text=True,
                       timeout=90)
    assert r.returncode == 0, (args, r.stderr[-1500:])
    return r.stderr


def drawn(log):
    return [p.split('\n', 1)[0] for p in log.split('fit: drawn: ')[1:]]


def shelf(env, base, name, view='list'):
    """What the PSP shelf draws, in `view`"""
    return drawn(run(env, '--shot', str(base / f'{name}.png'), '--screen', 'games', '--view', view,
                     '--status', STATUS))


def start(env, base, diatom_class, file, n):
    """The launcher started straight into `file` of the PSP shelf, a stand-in
    Diatom on the resident's socket; the game ended on the launcher's clock
    after a second. The RUN line Diatom was sent (None for none) and the
    launcher's log."""
    dsock = Path(tempfile.gettempdir()) / f'zyperos-pspxmb-{os.getpid()}-{n}.sock'
    if dsock.exists():
        dsock.unlink()
    diatom = diatom_class(dsock)
    try:
        log = run(env, extra={'ZYPEROS_AUTOLAUNCH': f'PSP\t{file}', 'ZYPEROS_AUTOSTOP_S': '1',
                              'ZYPEROS_DIATOM_SOCKET': str(dsock),
                              'ZYPEROS_DIATOM_PIDFILE': str(base / f'diatom-{n}.pid')})
    finally:
        diatom.close()
        if dsock.exists():
            dsock.unlink()
    runs = [l for l in diatom.lines if l.startswith('RUN\t')]
    return (runs[-1] if runs else None), log


def game_tab(env, base, gm, dw, file):
    """The in-game menu's Game tab over `file` of the PSP shelf, its rows'
    words: the launcher in desk mode started straight into the game, a
    stand-in Diatom on the resident's socket that says PAUSED once the game
    runs, as Diatom does when MENU is pressed. None when the menu never
    came."""

    class Diatom(gm.Diatom):
        """And a line of its own to the launcher, as MENU's pause is"""
        def __init__(self, path):
            self.conns = []
            super().__init__(path)

        def talk(self, c):
            self.conns.append(c)
            super().talk(c)

        def push(self, line):
            for c in list(self.conns):
                try:
                    c.sendall((line + '\n').encode())
                except OSError:
                    pass

    n = file.replace(' ', '-')
    sock = Path(tempfile.gettempdir()) / f'zyperos-pspxmb-{os.getpid()}-{n}.sock'
    dsock = Path(tempfile.gettempdir()) / f'zyperos-pspxmb-{os.getpid()}-{n}-d.sock'
    for f in (sock, dsock):
        f.unlink(missing_ok=True)
    e = dict(env, ZYPEROS_DESK_SOCK=str(sock), ZYPEROS_DESK_FORCE='1', ZYPEROS_DIATOM_SOCKET=str(dsock),
             ZYPEROS_DIATOM_PIDFILE=str(base / f'diatom-{n}.pid'), ZYPEROS_AUTOLAUNCH=f'PSP\t{file}')
    e.pop('ZYPEROS_HEADLESS', None)
    diatom = Diatom(dsock)
    logp = base / f'menu-{n}.log'
    proc = subprocess.Popen([str(BIN), '--device', 'brick'], env=e, cwd=ROOT, stdout=open(logp, 'w'),
                            stderr=subprocess.STDOUT)
    w = dw.Walk(sock, proc, logp)
    try:
        if dw.until(lambda: proc.poll() is not None or (sock.exists() and 'RUN' in diatom.words()), 30) and \
                proc.poll() is None:
            diatom.push('PAUSED')
        if proc.poll() is None and dw.until(lambda: w.at(None, 'Continue'), 20):
            return w.rows()
        print(f'    Diatom was sent {diatom.words()}; the launcher said:')
        print('    ' + '\n    '.join(logp.read_text(errors='replace').splitlines()[-12:]))
        return None
    finally:
        if proc.poll() is None:
            proc.kill()
        proc.wait()
        diatom.close()
        for f in (sock, dsock):
            f.unlink(missing_ok=True)


def fields(line):
    return dict(f.split('=', 1) for f in line.split('\t')[1:] if '=' in f) if line else {}


def main():
    if not BIN.is_file():
        print('check-pspxmb: build-native/zyperos missing (make native)')
        return 1
    gm = module('ingame_colors', ROOT / 'tools/ingame-colors-check.py')
    tmp = Path(tempfile.mkdtemp(prefix='zyperos-pspxmb-'))
    base = tmp / 'card'
    env, folder = make_card(base)
    names = [Path(g).stem for g in GAMES]

    print('a card with no PSP firmware:')
    got = shelf(env, base, 'none')
    check(all(n in got for n in names) and 'XMB' not in got, f'the PSP shelf draws its games and no XMB ({got})')
    line, log = start(env, base, gm.Diatom, 'XMB.xmb', 0)
    check(line is None and 'autolaunch: no PSP / XMB.xmb in the library' in log,
          'and nothing starts as the XMB: the library has no such entry')

    print("the firmware's menu program on the card (a stand-in):")
    prog = base / PROGRAM
    prog.parent.mkdir(parents=True)
    prog.write_bytes(b'stand-in, not the firmware' * 8)
    got = shelf(env, base, 'there')
    at = [got.index(n) if n in got else -1 for n in ['XMB'] + names]
    check(at[0] >= 0 and all(a > at[0] for a in at[1:]), f'the PSP shelf draws XMB, first, then its games ({got})')
    menu = drawn(run(env, '--shot', str(base / 'menu.png'), '--screen', 'games', '--view', 'list',
                     '--menu', 'Games', '--status', STATUS))
    check('2' in menu and '3' not in menu,
          f'the shelf\'s MENU counts two games: the XMB is none ({[m for m in menu if m.isdigit()]})')

    line, log = start(env, base, gm.Diatom, 'XMB.xmb', 1)
    f = fields(line)
    check(f.get('rom') == str(prog), f'A on it: the game Diatom is sent is the firmware\'s file ({f.get("rom")})')
    check(f.get('core', '').endswith('/cores/ppsspp_libretro.so') and f.get('tag') == 'PSP',
          f'on the shelf\'s core, as a PSP game ({f.get("core")}, {f.get("tag")})')
    check(f.get('browse') == str(folder),
          f'with browse= the shelf\'s folder, where the XMB lists games from ({f.get("browse")})')

    line, log = start(env, base, gm.Diatom, GAMES[0], 2)
    f = fields(line)
    check(f.get('rom') == str(folder / GAMES[0]) and 'browse' not in f,
          f'A on a game beside it: that game\'s file, and no browse= ({f.get("rom")}, {f.get("browse")})')

    print('Delete Game on it, walked in desk mode:')
    dw = module('deskwalk', ROOT / 'tools/deskwalk.py')
    sock = Path(tempfile.gettempdir()) / f'zyperos-pspxmb-{os.getpid()}-walk.sock'
    sock.unlink(missing_ok=True)
    e = dict(env, ZYPEROS_DESK_SOCK=str(sock), ZYPEROS_DESK_FORCE='1')
    e.pop('ZYPEROS_HEADLESS', None)
    logp = base / 'walk.log'
    proc = subprocess.Popen([str(BIN), '--device', 'brick'], env=e, cwd=ROOT, stdout=open(logp, 'w'),
                            stderr=subprocess.STDOUT)
    w = dw.Walk(sock, proc, logp)
    try:
        # The shelf opens where the last game left it (Lumines, above)
        check(w.up() and dw.until(lambda: w.at('systems') or w.at('games'), 20) and
              (w.at('games') or w.step('a', 'games')) and (w.at('games', 'XMB') or w.to('left', 'XMB', 'games', most=4)),
              f'on the PSP shelf, the XMB one step before its first game ({w.state().get("focus")})')
        check(w.step('x', 'XMB') and w.to('down', 'Delete Game', most=24), 'X: its details, down to Delete Game')
        w.press('a')
        stays = "The XMB is the PSP's own menu. It stays."
        check(dw.until(lambda: stays in ' '.join(w.drawn()), 15),
              f'A: "{stays}", with no question asked ({w.state()})')
        check(not any('Its saves and states' in d for d in w.drawn()), 'the question a game is asked never came')
    finally:
        if proc.poll() is None:
            proc.kill()
        proc.wait()
        sock.unlink(missing_ok=True)
    got = shelf(env, base, 'after')
    check('XMB' in got and prog.is_file(), 'the entry and the firmware\'s file are still there')

    print('the in-game menu over it, and over a game beside it:')
    for file, name, states in (('XMB.xmb', 'XMB', False), (GAMES[0], names[0], True)):
        rows = game_tab(env, base, gm, dw, file)
        check(rows is not None and all((r in rows) == states for r in ('Save', 'Load', 'Quick Slot')) and
              all(r in rows for r in ('Continue', 'Core Settings', 'Reset', 'Quit')),
              f'{name}: its Game tab has {"Save, Load and Quick Slot" if states else "no Save, Load or Quick Slot"}, '
              f'and Continue, Core Settings, Reset and Quit ({rows})')

    if fails:
        print(f'\n{len(fails)} failed; the card is kept in {tmp}')
        return 1
    shutil.rmtree(tmp, ignore_errors=True)
    print('\nall passed')
    return 0


if __name__ == '__main__':
    sys.exit(main())
