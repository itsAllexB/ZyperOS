CHECKS += check-i18n-shots-tool
#| `tools/i18n-shots.py`'s own rules, without a launcher: which runs say of every string whether a
#| shot draws it (and fail on one drawn in none that `tools/i18n-unshot.txt` does not list): the
#| whole run, and English alone on every handheld (`make check-i18n-drawn`, which the merge train
#| runs after its preflight when its PRs change a string or a shot); not a run of some shots, of
#| another language, of English with another, or of some handhelds
