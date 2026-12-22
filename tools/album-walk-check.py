#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-album-walk: Album in the real launcher, by its keys (DESIGN.md 11.68).

The real launcher (build-native/zyperos, make native) in desk mode's dummy
window as the Pixel 2, on the README's demonstration card with six
screenshots as the hotkey names them and one file of the player's own in
Pictures/. The home starts on Album's group. Then:

  - A opens its page, on the Library, on the newest picture;
  - Right goes to the next picture, and A opens it in the viewer;
  - Right there steps to the picture after; MENU opens its sheet and B
    closes it;
  - X deletes the picture on the screen at once: its file is in
    .album/deleted under its own path, .album/deleted.txt has its line, and
    the viewer is on the picture that took its place;
  - B goes back to the Library, on that picture;
  - R1 turns to Albums, on Favorites; A on Recently Deleted (the last
    album) opens it on the deleted picture; Y there restores it: the file
    is back, and the album is empty;
  - B, then B again, and the home is back.

Delete reads the card no second time: the page reads it once, as it opens.

Then a second card, with fifteen photos of 12 megapixels in Pictures/, slow
to read: A opens the page and MENU opens its menu before they are in. The
pictures in sight are all read while the menu is up, as they are with none.

Every wait is for an event, never a time or a count of frames
(tools/deskwalk.py): the screen and the focus desk's `state` says.

    python3 tools/album-walk-check.py          (make check-album-walk, after make native)
    python3 tools/album-walk-check.py --binary PATH    another launcher's walk
"""
import argparse
import importlib.machinery
import importlib.util
import os
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

fails = []


def check(ok, what):
    print(('  ok   ' if ok else '  FAIL ') + what)
    if not ok:
        fails.append(what)


def module(name, path):
    loader = importlib.machinery.SourceFileLoader(name, str(path))
    spec = importlib.util.spec_from_loader(name, loader)
    mod = importlib.util.module_from_spec(spec)
    loader.exec_module(mod)
    return mod


# The smallest PNG there is: one grey pixel. The page reads names and the
# viewer reads the file; neither needs more.
PNG = bytes.fromhex('89504e470d0a1a0a0000000d4948445200000001000000010800000000'
                    '3a7e9b550000000a49444154789c6360000000020001e221bc33'
                    '0000000049454e44ae426082')

SHOTS = ['SNES/Super Metroid (USA) 2026-11-20 09.12.40.png',
         'SNES/Super Metroid (USA) 2026-11-20 09.10.00.png',
         'PlayStation/Metal Gear Solid (USA) 2026-11-19 12.44.09.png',
         'SNES/Super Metroid (USA) 2026-11-18 21.40.05.png',
         'PlayStation/Metal Gear Solid (USA) 2026-11-17 10.00.00.png',
         'SNES/A Game Since Deleted (USA) 2026-11-16 17.20.48.png']


def under_menu(binary, desk, rs, dw, tmp):
    """Photos slow to read, and the page's menu opened before they are in"""
    from PIL import Image

    card = tmp / 'card-photos'
    rs.demo_card(card, None, {'artwork': {}})
    desk.card_sounds(card)
    (card / 'Pictures').mkdir(exist_ok=True)
    photo = tmp / 'photo.jpg'
    Image.linear_gradient('L').resize((4000, 3000)).convert('RGB').save(photo, quality=85)
    for k in range(15):
        f = card / f'Pictures/Photo {k:02d}.jpg'
        f.write_bytes(photo.read_bytes())
        os.utime(f, (1790000000 + k * 60, 1790000000 + k * 60))
    env = desk.card_env(card, None)
    subprocess.run([str(binary), '--set', 'tour.done=1'], env=env, check=True, stdout=subprocess.DEVNULL)
    subprocess.run([str(binary), '--set', 'startup_system=Album'], env=env, check=True, stdout=subprocess.DEVNULL)
    sock = Path(tempfile.gettempdir()) / f'zyalbum-menu-{os.getpid()}.sock'
    sock.unlink(missing_ok=True)
    log = tmp / 'pixel2-photos.log'
    e = dict(env, ZYPEROS_DESK_SOCK=str(sock), SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
             ZYPEROS_DESK_FORCE='1')
    e.pop('ZYPEROS_HEADLESS', None)
    proc = subprocess.Popen([str(binary), '--device', 'pixel2'], env=e, stdout=open(log, 'w'),
                            stderr=subprocess.STDOUT)
    w = dw.Walk(sock, proc, log)
    read = 'album: in sight read'
    try:
        check(w.up('systems'), 'photos: the home is up, on Album')
        check(w.step('a', 'Album Library', 'Pictures/Photo 14.jpg'), 'A opens its page, on the newest photo')
        if read in w.text():
            print('  note the photos were read before MENU was pressed: nothing to see under the menu')
        check(w.step('menu', 'Album'), 'MENU opens its menu')
        check(dw.until(lambda: proc.poll() is not None or read in w.text()) and read in w.text(),
              'the photos in sight are read with the menu up')
        check(w.step('b', 'Album Library', 'Pictures/Photo 14.jpg'), 'B closes the menu')
        check(w.step('b', 'systems'), 'B: the home')
    finally:
        if proc.poll() is None:
            proc.kill()
        proc.wait()
        sock.unlink(missing_ok=True)
    return log


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--binary', default=str(ROOT / 'build-native/zyperos'))
    args = ap.parse_args()
    binary = Path(args.binary)
    if not binary.is_file():
        print(f'check-album-walk: {binary} missing (make native)')
        return 1
    desk = module('desk', ROOT / 'tools/desk')
    rs = module('readme_shots', ROOT / 'tools/readme-shots.py')
    dw = module('deskwalk', ROOT / 'tools/deskwalk.py')
    tmp = Path(tempfile.mkdtemp(prefix='zyperos-album-walk-'))
    card = tmp / 'card'
    rs.demo_card(card, None, {'artwork': {}})
    desk.card_sounds(card)
    for f in SHOTS:
        (card / 'Screenshots' / f).parent.mkdir(parents=True, exist_ok=True)
        (card / 'Screenshots' / f).write_bytes(PNG)
    (card / 'Pictures').mkdir(exist_ok=True)
    (card / 'Pictures/World Map.png').write_bytes(PNG)
    os.utime(card / 'Pictures/World Map.png', (1700000000, 1700000000))   # 2023: the oldest of all
    env = desk.card_env(card, None)
    subprocess.run([str(binary), '--set', 'tour.done=1'], env=env, check=True, stdout=subprocess.DEVNULL)
    subprocess.run([str(binary), '--set', 'startup_system=Album'], env=env, check=True, stdout=subprocess.DEVNULL)

    sock = Path(tempfile.gettempdir()) / f'zyalbum-{os.getpid()}.sock'
    sock.unlink(missing_ok=True)
    log = tmp / 'pixel2.log'
    e = dict(env, ZYPEROS_DESK_SOCK=str(sock), SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
             ZYPEROS_DESK_FORCE='1')
    e.pop('ZYPEROS_HEADLESS', None)
    proc = subprocess.Popen([str(binary), '--device', 'pixel2'], env=e, stdout=open(log, 'w'),
                            stderr=subprocess.STDOUT)
    w = dw.Walk(sock, proc, log)
    shot = ['Screenshots/' + f for f in SHOTS]
    gone = card / '.album/deleted' / shot[2]
    try:
        check(w.up('systems'), 'the home is up, on Album')
        check(w.step('a', 'Album Library', shot[0]), 'A opens its page, on the newest picture')
        check(w.step('right', 'Album Library', shot[1]), 'Right: the next picture')
        check(w.step('a', 'Album Viewer', shot[1]), 'A opens it in the viewer')
        check(w.step('right', 'Album Viewer', shot[2]), 'Right there: the picture after')
        check(w.step('menu', 'Album Sheet'), 'MENU opens its sheet')
        check(w.step('b', 'Album Viewer', shot[2]), 'B closes the sheet')
        check(w.step('x', 'Album Viewer', shot[3]), 'X deletes it at once, and the next takes its place')
        check(w.text().count('album: read the card') == 1, 'and the card is read no second time for it')
        check(gone.is_file() and not (card / shot[2]).exists(), 'its file is in .album/deleted, under its own path')
        lst = card / '.album/deleted.txt'
        check(lst.is_file() and lst.read_text().rstrip('\n').endswith('\t' + shot[2]), 'and the list has its line')
        check(w.step('b', 'Album Library', shot[3]), 'B: the Library, on that picture')
        check(w.step('r1', 'Album Albums', 'Favorites'), 'R1: Albums, on Favorites')
        ok = True
        for _ in range(12):
            if w.at('Album Albums', 'Recently Deleted'):
                break
            was = w.state().get('cursor')
            w.press('right')
            ok = dw.until(lambda: proc.poll() is not None or w.state().get('cursor') != was)
            if not ok:
                break
        check(ok and w.at('Album Albums', 'Recently Deleted'), 'Recently Deleted is the last album')
        check(w.step('a', 'Album Recently Deleted', shot[2]), 'A opens it, on the deleted picture')
        check(w.step('y', 'Album Recently Deleted', ''), 'Y restores it, and the album is empty')
        check((card / shot[2]).is_file() and not gone.exists(), 'its file is back where it was')
        check(w.step('b', 'Album Albums'), 'B: the albums')
        check(w.step('b', 'systems'), 'B: the home')
    finally:
        if proc.poll() is None:
            proc.kill()
        proc.wait()
        sock.unlink(missing_ok=True)
    log2 = under_menu(binary, desk, rs, dw, tmp)
    if fails:
        print(f'check-album-walk: {len(fails)} failed (logs {log}, {log2})')
        return 1
    print('ok: Album by its keys: the Library, the viewer and its sheet, Delete into Recently Deleted, and Restore; '
          'photos read under its menu')
    return 0


if __name__ == '__main__':
    sys.exit(main())
