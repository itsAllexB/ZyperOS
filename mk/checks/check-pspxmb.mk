CHECKS += check-pspxmb
#| the XMB on the PSP shelf (src/pspxmb.h): its entry's file name and shelf, added to a listing once
#| and first, kept first after a sort, and the firmware's menu program under the saves folder
#| (tools/pspxmb-check.c); then the real launcher, headless, on a made-up card with the PSP shelf's
#| two games (tools/pspxmb-check.py): with no PSP firmware the shelf draws its games and no XMB and
#| nothing starts as one; with a stand-in for the firmware's menu program where PPSSPP keeps it
#| (`Saves/PSP/NAND/flash0/vsh/module/vshmain.prx`, made-up bytes) the shelf draws XMB first and the
#| shelf's MENU still counts two games; A on it sends Diatom (a stand-in that keeps every line) a RUN whose
#| game is that file, on the shelf's core, with `browse=` the shelf's folder; A on a game beside it
#| sends the game's own file and no `browse=`; Delete Game on it, walked in desk mode, says it
#| stays, asks nothing and deletes nothing; and the in-game menu over it has no Save, Load or Quick
#| Slot row, over a game beside it the three

.PHONY: check-pspxmb
check-pspxmb: build-native/pspxmb-check native
	@./build-native/pspxmb-check
	@python3 tools/pspxmb-check.py

build-native/pspxmb-check: tools/pspxmb-check.c src/pspxmb.c src/pspxmb.h src/library.h FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -D_GNU_SOURCE -O1 -g -o $@ tools/pspxmb-check.c src/pspxmb.c
