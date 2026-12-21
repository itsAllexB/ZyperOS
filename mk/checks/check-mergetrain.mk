CHECKS += check-mergetrain
#| `tools/merge-train.py`'s merges in a scratch repository: two branches that each add a check to
#| the Makefile's `.PHONY` and `CHECKS` and a row here merge with both kept, a name in the middle
#| or at the start of a list too, and a row added beside one the other PR rewrote (both, the
#| rewrite kept); a rule's body of plain words, one row written two ways, prose by the rows and any
#| other file stop the train at that PR, the train as it was; the table written again after the
#| merges (`tools/building-doc.py`, a stand-in); and `--merge`'s step played here: the second PR on
#| a main with the first would not land the train's tree, main merged into its branch with that
#| tree does, a difference outside the lists refused; and the flake register: the checks a gate's
#| logs say failed, each with its log's first FAIL line (a time limit's own words for one stopped
#| there), put in `failures.tsv` with the train and the date, one that failed before within 14 days
#| said "SEEN BEFORE: root-fix required" with the earlier dates; and a check slot waited for, who
#| holds both said while it waits, the train stopped at the wait's end saying who held them; and fail
#| fast: a make check that failed on the Mac ends the gate, the Linux half not started and said not run;
#| and a train that changes a string or a shot (`res/strings/`, `src/shots.c`, `tools/i18n-shots.py`,
#| `tools/i18n-unshot.txt`) runs `make check-i18n-drawn` right after the preflight, one that changes
#| none does not, and its failure ends the gate before make check
