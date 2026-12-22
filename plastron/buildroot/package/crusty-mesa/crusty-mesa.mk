################################################################################
#
# crusty-mesa: PortMaster's Westonpack ports, drawn with Mesa
#
################################################################################

CRUSTY_MESA_VERSION = 1.0
CRUSTY_MESA_SITE = $(BR2_EXTERNAL_PX2_PATH)/package/crusty-mesa/src
CRUSTY_MESA_SITE_METHOD = local
CRUSTY_MESA_LICENSE = GPL-3.0+
CRUSTY_MESA_LICENSE_FILES = LICENSE

# Crusty looks its udev calls up in this library, which finds them in the
# libraries it needs: the system's libudev, needed by its path, because by its
# name the loader would find Crusty's own (its folder is first on the library
# path, with a libudev.so.1). A library whose soname is that path makes the
# linker write it down so; that one is only for the link.
define CRUSTY_MESA_BUILD_CMDS
	echo > $(@D)/udev-path.c
	$(TARGET_CC) $(TARGET_CFLAGS) $(TARGET_LDFLAGS) -shared -fPIC \
		-Wl,-soname,/usr/lib/libudev.so.1 -o $(@D)/udev-path.so $(@D)/udev-path.c
	$(TARGET_CC) $(TARGET_CFLAGS) $(TARGET_LDFLAGS) -Wall -Wextra -shared -fPIC \
		-Wl,-soname,libcrusty-mesa.so -o $(@D)/libcrusty-mesa.so \
		$(@D)/crusty-mesa.c -Wl,--no-as-needed $(@D)/udev-path.so
endef

define CRUSTY_MESA_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/libcrusty-mesa.so $(TARGET_DIR)/usr/lib/zyperos/libcrusty-mesa.so
endef

$(eval $(generic-package))
