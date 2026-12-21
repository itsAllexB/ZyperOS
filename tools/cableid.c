/* SPDX-License-Identifier: GPL-3.0-only */
/* cableid: this handheld's own place on its USB cable's network
 * (src/cableid.h), for plastron's gadget scripts at boot, which give usb0
 * its MAC addresses before anything can bind the gadget, and Developer
 * Mode's address and udhcpd with its bind. The launcher makes the same with
 * the same code (plat_cable_id), from the same serial or the same kept
 * value.
 *
 *   cableid DEVICE USERDATA [UDHCPD_CONF]
 *
 * DEVICE is the device's id ("pixel2"), USERDATA its card folder
 * (/mnt/SDCARD/.userdata/pixel2), where a made value is kept when neither
 * the chip nor the device tree has a serial of the unit's own
 * (cableid_serial). With UDHCPD_CONF, udhcpd's file for the cable is
 * written there too. It prints shell assignments for `eval`, one a line,
 * whose values are digits, dots, colons, lower case letters and dashes:
 *
 *   CABLE_ADDR=10.42.99.45
 *   CABLE_PEER=10.42.99.46
 *   CABLE_PREFIX=30
 *   CABLE_DEV_MAC=02:e5:65:03:35:01
 *   CABLE_HOST_MAC=5c:5a:59:e5:65:03
 *   CABLE_NAME=pixel2-4f2a
 *   WLAN_MAC=ba:c0:c5:75:fb:9c
 *
 * WLAN_MAC is the built-in Wi-Fi's own address from the same value
 * (cableid_wlan_mac), which the TrimUI handhelds' Wi-Fi script gives their
 * XR829 as its driver loads; the gadget scripts leave it.
 *
 * Exit 1, and nothing printed, when it could not make them. CABLEID_DT
 * names another device tree serial file (its compatible beside it), for
 * tools/cableway-check.sh and tools/wifi-start-check.sh, and then no
 * nvmem devices are read unless CABLEID_NVMEM names a folder of them
 * (tools/cableid-check.c's pretend Rockchip OTP), so a check on a computer
 * with an OTP of its own never reads that. */
#include "../src/cableid.h"

#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv)
{
	char serial[64], keep[320], conf[600], wlan[18];
	const char *keeps[2], *dt = getenv("CABLEID_DT"), *nv = getenv("CABLEID_NVMEM");
	const char *nvmem = nv && *nv ? nv : dt && *dt ? NULL : CABLEID_NVMEM;
	cable_id id;

	if (argc < 3 || argc > 4) {
		fprintf(stderr, "usage: %s DEVICE USERDATA [UDHCPD_CONF]\n", argv[0]);
		return 2;
	}
	snprintf(keep, sizeof keep, "%s/" CABLEID_KEEP_NAME, argv[2]);
	keeps[0] = keep;
	keeps[1] = CABLEID_RUN_KEEP;
	if (!cableid_serial(nvmem, dt && *dt ? dt : CABLEID_DT_SERIAL, keeps, 2, serial, sizeof serial) ||
	    !cableid_make(argv[1], serial, &id) || !cableid_wlan_mac(serial, wlan, sizeof wlan)) {
		fprintf(stderr, "cableid: no cable address for %s\n", argv[1]);
		return 1;
	}
	if (argc == 4 && (!cableid_udhcpd_conf(&id, CABLEID_UDHCPD_LEASES, conf, sizeof conf) ||
	                  !cableid_write(argv[3], conf)))
		fprintf(stderr, "cableid: %s not written\n", argv[3]);
	printf("CABLE_ADDR=%s\nCABLE_PEER=%s\nCABLE_PREFIX=" CABLEID_PREFIX "\n"
	       "CABLE_DEV_MAC=%s\nCABLE_HOST_MAC=%s\nCABLE_NAME=%s\nWLAN_MAC=%s\n",
	       id.addr, id.peer, id.dev_mac, id.host_mac, id.name, wlan);
	return 0;
}
