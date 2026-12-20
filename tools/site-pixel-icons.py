#!/usr/bin/env python3
"""The pixel icons zyperos.com shows (the facts row, the chapters, the install
steps), drawn as the ZyperOS videos draw theirs (video/src/kit/icons.ts): a
20 x 20 grid, flat colours lit from the left and shaded on the right, and an
outline in a dark shade of the icon's own colour. The microSD card and the
padlock are the kit's own, reviewed for the videos. Each icon is written at
4 video pixels an art pixel, web/site/pixel/icons/<name>.png, and the page shows
it at half that size.

    python3 tools/site-pixel-icons.py [--sheet OUT.png]

Needs Pillow. Run it again after an icon changes, and commit what it writes.
"""
import argparse
import json
from pathlib import Path

from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parents[1]
N = 20
class G:
    def __init__(s, n=N): s.n=n; s.g=[['.']*n for _ in range(n)]
    def px(s,x,y,c):
        if 0<=x<s.n and 0<=y<s.n: s.g[y][x]=c
    def rect(s,x0,y0,x1,y1,c):
        for y in range(y0,y1+1):
            for x in range(x0,x1+1): s.px(x,y,c)
    def box(s,x0,y0,x1,y1,fill,light,dark):
        s.rect(x0,y0,x1,y1,fill)
        s.rect(x0,y0,x0,y1,light); s.rect(x0,y0,x1,y0,light)
        s.rect(x1,y0,x1,y1,dark); s.rect(x0,y1,x1,y1,dark)
    def disc(s,cx,cy,r,c,ring=None):
        for y in range(s.n):
            for x in range(s.n):
                d=((x-cx)**2+(y-cy)**2)**0.5
                if d<=r+0.3: s.px(x,y,c)
    def ring(s,cx,cy,r0,r1,c,a0=None,a1=None):
        import math
        for y in range(s.n):
            for x in range(s.n):
                d=((x-cx)**2+(y-cy)**2)**0.5
                if r0-0.4<=d<=r1+0.4:
                    if a0 is not None:
                        a=math.degrees(math.atan2(cy-y,x-cx))%360
                        if not (a0<=a<=a1): continue
                    s.px(x,y,c)
    def outline(s):
        out=[r[:] for r in s.g]
        for y in range(s.n):
            for x in range(s.n):
                if s.g[y][x]!='.': continue
                for dx,dy in ((1,0),(-1,0),(0,1),(0,-1)):
                    X,Y=x+dx,y+dy
                    if 0<=X<s.n and 0<=Y<s.n and s.g[Y][X] not in '.#':
                        out[y][x]='#'; break
        s.g=out; return s
    def rows(s): return [''.join(r) for r in s.g]

ICONS={}
LIME={'A':'#dcff7a','B':'#bef23c','C':'#8fb82a'}
CREAM={'D':'#f1f0ea','E':'#c9c7bc','F':'#8f8d84'}
DARK={'H':'#5a5e62','I':'#3a3d40','J':'#26282b'}

# a game cartridge: grey shell, ridges at the top, a lime label
g=G(); g.box(3,2,16,17,'E','D','F'); g.rect(4,3,15,4,'E')
for x in range(5,15,2): g.px(x,3,'F')
g.box(5,6,14,14,'B','A','C'); g.rect(7,8,12,8,'A'); g.rect(7,10,10,10,'C')
g.rect(3,17,16,17,'F'); g.rect(6,16,13,17,'F'); g.px(3,2,'.'); g.px(16,2,'.')
ICONS['cart']=(g.outline(),{**CREAM,**LIME,'#':'#5c5b55'})

# wi-fi: a dot and three lime arcs, gaps between them
g=G(); cx,cy=9.5,15.5
for r0,r1 in ((3.2,4.4),(6.4,7.6),(9.6,10.8)): g.ring(cx,cy,r0,r1,'B',38,142)
g.disc(cx,cy,1.4,'B'); g.rect(9,15,10,15,'A')
ICONS['wifi']=(g.outline(),{**LIME,'#':'#3f5212'})

# a heart, pink, lit at the top left
g=G()
heart=["....................","....................","...#####....#####...","..#AAAAA#..#AAAAA#..","..#AABBBB##BBBBBB#..",".#AABBBBBBBBBBBBBC#.",".#ABBBBBBBBBBBBBBC#.",".#ABBBBBBBBBBBBBBC#.",".#BBBBBBBBBBBBBBBC#.","..#BBBBBBBBBBBBBC#..","...#BBBBBBBBBBBC#...","....#BBBBBBBBBC#....",".....#BBBBBBBC#.....","......#BBBBBC#......",".......#BBBC#.......","........#BC#........",".........##.........","....................","....................","...................."]
ICONS['heart']=(heart,{'#':'#6e1f3a','A':'#ffc2d6','B':'#e8638c','C':'#b23a62'})

# a folder: the tab, the back, the front lit
g=G(); g.box(2,4,8,6,'E','D','F'); g.box(2,6,17,16,'F','E','F'); g.box(2,8,17,16,'B','A','C')
ICONS['folder']=(g.outline(),{**LIME,**CREAM,'#':'#3f5212'})

# a house: a roof, cream walls, a lime door and window
g=G()
for i in range(8): g.rect(9-i,2+i,10+i,2+i,'C' if i==7 else ('A' if i<2 else 'B'))
g.rect(1,9,18,9,'C'); g.box(3,10,16,17,'D','D','F'); g.box(8,12,11,17,'I','H','J'); g.box(12,11,15,13,'B','A','C'); g.px(10,15,'B')
ICONS['house']=(g.outline(),{**LIME,**CREAM,**DARK,'#':'#3a3d40'})

# a game box (box art): a case with a picture: sky, hills, a sun
g=G(); g.box(3,1,16,18,'I','H','J'); g.rect(5,3,14,12,'K'); g.rect(5,10,14,12,'B'); g.rect(8,9,11,9,'B'); g.rect(11,4,12,5,'L'); g.rect(5,14,12,14,'E'); g.rect(5,16,9,16,'F')
ICONS['boxart']=(g.outline(),{**LIME,**CREAM,**DARK,'K':'#74b0ff','L':'#ffd84d','#':'#1a1c1b'})

# a floppy disk for saves: dark body, the metal shutter, a cream label
g=G(); g.box(2,2,17,17,'I','H','J'); g.px(17,2,'.'); g.box(6,2,13,7,'E','D','F'); g.rect(10,3,11,6,'I'); g.box(4,10,15,17,'D','D','E'); g.rect(6,12,13,12,'B'); g.rect(6,14,11,14,'F')
ICONS['floppy']=(g.outline(),{**LIME,**CREAM,**DARK,'#':'#111312'})

# a gamepad: a cream body with round grips, a dark d-pad, two lime buttons
pad=["....................","....................","....................","....................","...##############...","..#DDDDDDDDDDDDDD#..",".#DDDDDDDDDDDDDDDF#.",".#DDDIDDDDDDDDBBDF#.",".#DDDIDDDDDDDDBBDF#.",".#DIIIIIDDDDBBDDDF#.",".#DDDIDDDDDDBBDDDF#.",".#DDDIDDDEEDDDDDDF#.",".#DDDDDDDDDDDDDDDF#.",".#DDDDDFFFFFFDDDDF#.",".#DDDDF######FDDDF#.",".#DDDF#......#FDDF#.","..#FF#........#FF#..","...##..........##...","....................","...................."]
ICONS['pad']=(pad,{**LIME,**CREAM,**DARK,'#':'#5c5b55'})

# a USB-C cable: a plug and its cord curling away
g=G(); g.box(7,1,12,4,'E','D','F'); g.box(6,5,13,11,'I','H','J'); g.rect(8,7,11,7,'B'); g.rect(9,12,10,13,'I')
for (x,y) in [(9,14),(9,15),(8,16),(7,16),(6,17),(5,17),(4,17)]: g.rect(x,y,x+1,y,'H')
ICONS['cable']=(g.outline(),{**LIME,**CREAM,**DARK,'#':'#111312'})

# a cassette: dark shell, a lime label, two reels
g=G(); g.box(1,4,18,15,'I','H','J'); g.box(3,6,16,10,'B','A','C'); g.disc(6.5,8,1.6,'D'); g.disc(12.5,8,1.6,'D'); g.px(6,8,'I'); g.px(13,8,'I'); g.rect(8,8,11,8,'C'); g.box(5,12,14,15,'H','H','J')
ICONS['cassette']=(g.outline(),{**LIME,**CREAM,**DARK,'#':'#111312'})

# a battery on its side: cream case, a nub, three lime cells
g=G(); g.box(1,5,16,14,'D','D','F'); g.box(17,8,18,11,'E','D','F'); g.rect(3,7,14,12,'I')
for i in range(3): g.box(4+i*4,8,6+i*4,11,'B','A','C')
ICONS['battery']=(g.outline(),{**LIME,**CREAM,**DARK,'#':'#5c5b55'})

# a handheld (a small Brick): dark body, a cream screen, a d-pad and buttons
g=G(); g.box(4,1,15,18,'I','H','J'); g.box(6,3,13,9,'D','D','E'); g.rect(7,5,9,5,'B'); g.rect(7,7,11,7,'F'); g.rect(6,12,8,12,'E'); g.rect(7,11,7,13,'E'); g.box(11,11,12,12,'B','A','C'); g.px(13,13,'E'); g.rect(8,16,11,16,'H')
ICONS['handheld']=(g.outline(),{**LIME,**CREAM,**DARK,'#':'#111312'})

# a laptop with a lime download arrow on its screen
g=G(); g.box(3,3,16,13,'I','H','J'); g.rect(5,5,14,11,'D'); g.rect(9,5,10,8,'B'); g.rect(6,8,13,8,'B'); g.rect(7,9,12,9,'B'); g.rect(8,10,11,10,'B'); g.rect(9,11,10,11,'B'); g.box(1,14,18,16,'E','D','F'); g.rect(8,15,11,15,'F')
ICONS['laptop']=(g.outline(),{**LIME,**CREAM,**DARK,'#':'#111312'})

# a power symbol: a lime ring broken at the top, and its bar
g=G(); g.ring(9.5,10.5,5.6,7.2,'B'); 
for y in range(1,10): 
    for x in range(8,12): g.px(x,y,'.')
g.rect(9,1,10,10,'A')
ICONS['power']=(g.outline(),{**LIME,'#':'#3f5212'})


# The kit's own two (video/src/kit/icons.ts), as Tarik picked them for the videos
KIT = {"sd": [["..##############..", ".#AAAAAAAAAAAAAA#.", ".#BCBCBCBCBCBCBB#.", ".#BDBDBDBDBDBDBB#.", ".#BDBDBDBDBDBDBB#.", ".#BDBDBDBDBDBDBB#.", ".#BDBDBDBDBDBDBB#.", ".#BBBBBBBBBBBB##..", ".#BBBBBBBBBBBB#...", ".#BBBBBBBBBBBB##..", ".#BBBBBBBBBBBBBB#.", ".#BEEEEEEEEEEEBB#.", ".#BFFFFFFFFFFFBB#.", ".#BFFFFFFFFFFFBB#.", ".#BFFFFFFFFFFFBB#.", ".#BFFFFFFFFFFFBB#.", ".#BFFFFFFFFFFFBB#.", ".#BFFFFFFFFFFFBB#.", ".#BGGGGGGGGGGGBB#.", ".#BBBBBBBBBBBBBB#.", ".#BBBBBBBBBBBBBB#.", "..##############.."], {"#": "#8f9396", "A": "#4a4d4b", "B": "#2b2d2c", "C": "#f2d27a", "D": "#d9a63e", "E": "#dcff7a", "F": "#bef23c", "G": "#8fb82a"}], "lock": [["....................", "....................", "........####........", "......##AAAA##......", ".....#AAAAAAAA#.....", "....#AAAAAAAAAA#....", "...#AAA######AAA#...", "...#AA#......#AA#...", "..#AAA#......#AAA#..", "..#AAA#......#AAA#..", "..#AA##########AA#..", ".#BBBBBBBBBBBBBBBB#.", ".#BCCCCCCCCCCCCCCD#.", ".#BCCCCCCCCCCCCCCD#.", ".#BCCCCCC##CCCCCCD#.", ".#BCCCCC####CCCCCD#.", ".#BCCCCC####CCCCCD#.", ".#BCCCCCC##CCCCCCD#.", ".#BCCCCCC##CCCCCCD#.", ".#BCCCCCC##CCCCCCD#.", ".#BCCCCCCCCCCCCCCD#.", ".#BCCCCCCCCCCCCCCD#.", ".#BDDDDDDDDDDDDDDD#.", "..################.."], {"#": "#3a2e08", "A": "#c9c7bc", "B": "#e2ff8a", "C": "#bef23c", "D": "#8fb82a"}]}
for _k, (_rows, _pal) in KIT.items():
    ICONS[_k] = (_rows, _pal)


def rows_of(grid):
    return grid.rows() if isinstance(grid, G) else grid


def draw(rows, pal, q):
    w, h = max(len(r) for r in rows), len(rows)
    im = Image.new("RGBA", (w * q, h * q), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    for y, r in enumerate(rows):
        for x, ch in enumerate(r):
            if ch != ".":
                d.rectangle([x * q, y * q, x * q + q - 1, y * q + q - 1], fill=pal[ch])
    return im


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--sheet", help="also write every icon on one sheet, for a review")
    a = ap.parse_args()
    out = ROOT / "web/site/pixel/icons"
    out.mkdir(parents=True, exist_ok=True)
    for name, (grid, pal) in ICONS.items():
        draw(rows_of(grid), pal, 4).save(out / f"{name}.png")
    if a.sheet:
        cell, q = 200, 8
        names = list(ICONS)
        sheet = Image.new("RGB", (cell * len(names), cell), "#1b1d1b")
        for i, name in enumerate(names):
            im = draw(rows_of(ICONS[name][0]), ICONS[name][1], q)
            sheet.paste(im, (i * cell + (cell - im.width) // 2, (cell - im.height) // 2), im)
        sheet.save(a.sheet)


if __name__ == "__main__":
    main()
