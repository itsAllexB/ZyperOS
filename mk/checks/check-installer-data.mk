CHECKS += check-installer-data
#@ handhelds
#| ZyperOS Installer for Android's data (`apps/android/app/src/main/assets/installer-data.json`): the
#| handhelds, the R36S's boards, the update's span and the closed files' lists, as
#| `tools/installer-data.py` writes them from `config/handhelds`, the profiles and the desktop
#| installer's tables (whose cargo tests hold the same file)

check-installer-data:
	@python3 tools/installer-data.py --check

# The file written again, after a handheld, a board or a closed-file rule changes
installer-data:
	python3 tools/installer-data.py
