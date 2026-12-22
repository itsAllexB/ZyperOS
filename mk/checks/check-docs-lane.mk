CHECKS += check-docs-lane
#| The docs lane's list (`tools/docs-lane.txt`, read by `tools/docs_lane.py`): every check it names is
#| a make target, and no text file git tracks names a docs file in its code (not a comment, a docstring,
#| prose or a patch), from the root, after `./`, `../` or a root (`$ROOT/`, `$(TOP)/`, `{ROOT}/`), or as a
#| joined folder (`ROOT / "site"`, `"res", "readme"`), or lists them by a pattern (`git ls-files '*.py'`,
#| `rglob('*.py')`, a folder's own listing only its folder's) or all of them (`git ls-files`), unless it is a script a lane check of that file
#| runs, a docs file itself, or a file an "allow" line names; so a pull request of docs files alone
#| cannot change what a firmware check reads. Its own tests on lists and trees of their own
#| (`tools/docs-lane-check.py`): globs and "not" lines, the checks for some files, a file that is not
#| docs refused, readers in every form and in any folder, and no reader in comments, prose, patches,
#| binary files, URLs or a folder's name as a plain word

check-docs-lane:
	@python3 tools/docs-lane-check.py && python3 tools/docs_lane.py --check
