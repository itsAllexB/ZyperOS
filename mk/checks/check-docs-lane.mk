CHECKS += check-docs-lane
#| The docs lane's list (`tools/docs-lane.txt`, read by `tools/docs_lane.py`): every check it names is
#| a make target, and no file of the Makefile, `mk/` or `tools/` names a docs file in its code (not a
#| comment or a docstring) unless it is a script a lane check of that file runs, a docs file itself,
#| or a generator an "allow" line names; so a pull request of docs files alone cannot change what a
#| firmware check reads. Its own tests on a list and a tree of their own (`tools/docs-lane-check.py`):
#| globs and "not" lines, the checks for some files, a file that is not docs refused, and readers found
#| in code but not in comments, docstrings or a lane check's own scripts

check-docs-lane:
	@python3 tools/docs-lane-check.py && python3 tools/docs_lane.py --check
