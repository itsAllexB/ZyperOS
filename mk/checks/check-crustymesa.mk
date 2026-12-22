CHECKS += check-crustymesa
#@ handhelds
#| PortMaster's Westonpack ports on Mesa (Alice In Clicheland's way, weston's `drm` backend): plastron's
#| crusty-mesa built for this computer and loaded as Crusty loads its libudev (`CRUSTY_LIBUDEV`), over
#| stand-ins for Mesa's libraries: the udev calls it answers are the system's, not Crusty's own (which
#| called themselves for ever), libgbm loads first, then each library is told to Crusty after it loaded,
#| one the system lacks is passed over, and a program that is no Crusty loads it unharmed; each
#| `sd/<device>/portmaster.txt` names a file its image has (`ports-libs.txt`), crusty-mesa where the GPU's
#| libraries are Mesa's; and Mesa's libgbm keeps its calls to itself (`package/mesa3d-px2`'s patch)
check-crustymesa:
	@CC="$(CC)" sh tools/crustymesa-check.sh
