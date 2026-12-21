CHECKS += check-readme-art
#| `tools/readme-art.py`'s drawing of the README's pictures (the banner, the numbers and the
#| buttons, light and dark), in one headless Chrome over DevTools: drawn twice into a scratch
#| folder, each run ending with Chrome's output kept out of its own (Google Chrome's updater holds
#| that 20 s and more after Chrome), every picture at its size, clear at its rounded corners and
#| solid inside them, the record of what they were drawn from beside them (the facts, and the page
#| and every file it loaded, the same files `res/readme/readme-art.json` records), the same bytes
#| both times, and `res/readme` left as it is (`tools/readme-art-check.py`; needs Chrome)

check-readme-art:
	@python3 -B tools/readme-art-check.py
