CHECKS += check-facts
#@ handhelds
#| what the README, zyperos.com and the Discord bot say of ZyperOS, held to where each fact lives
#| (`tools/facts.py`): the latest release (the newest `docs/releases/vX.Y.Z.md`) and the one before
#| it, the systems (`config/systems.cfg`'s shelves, Ports aside), the handhelds (the site's handheld
#| pages, the clone boards' aside, and those new in the release), the languages (`tools/i18n.py`),
#| Same Buttons' systems and System Update's battery; every "N systems", "N handhelds" and "N
#| languages", in figures or words, unless listed as a count of something else; the README's New
#| in, handheld cards and Supported systems, the landing page's system art and languages, the
#| guide's and blog's folders and file types, llms.txt, `site/release.json`, the bot's
#| `facts.js` (`--write` makes it) and BIOS files, and the README's drawn pictures
#| (`tools/readme-art.py --check`: the facts they show, and the page, fonts, icons, renders and
#| glyphs they were drawn from); each place that disagrees named with its line, the source's
#| value and the fix; then the same on scratch trees where a system, a handheld, a language and a
#| release are added, text is edited by hand and what the pictures are drawn from changes
#| (`tools/facts-check.py`)

check-facts:
	@python3 -B tools/facts.py --check
	@python3 -B tools/readme-art.py --check
	@python3 -B tools/facts-check.py
