/* SPDX-License-Identifier: GPL-3.0-only */
/* Each handheld's own place on its USB cable's network: its address, the
 * computer's, the two MAC addresses of the cable's network adapter (usb0's
 * own and the computer's side, NCM's dev_addr and host_addr), and its own
 * .local name. All of it is made here, from one value that is the unit's:
 * the SoC's serial, as the boot loader puts it in the device tree. None of
 * it carries the serial: each comes from a SHA-256 of a fixed prefix and the
 * serial (CABLEID_SALT), so the serial cannot be read back from the address,
 * the MACs or the name, and nothing made here matches any other id the
 * serial is used for.
 *
 * Why: every Pixel 2 and R36S was 10.42.0.1 and gave the computer 10.42.0.2
 * on the same two fixed MAC addresses, every Brick and Smart Pro 10.55.0.2.
 * Two handhelds of one kind on one computer were two interfaces with one
 * subnet, one local address and one peer MAC: the computer routed the
 * handheld's address down one of them only, and both answered zyperos.local.
 * Now each one is a network of its own, and has a name of its own beside
 * zyperos.local (mdns.h), which every handheld keeps answering.
 *
 * The address: a /30 inside 10.42.0.0/16, the handheld at its first address
 * (.1 of the block) and the computer at its second (.2, udhcpd's one lease).
 * Third octets 0 and 1 are left out: 10.42.0.0/24 is NetworkManager's shared
 * connection and the old fixed address, and 10.42.1.0/24 is the hotspot's
 * (captive.h), which the Brick can run beside its cable. That leaves 254 x
 * 64 = 16,256 blocks, so two given handhelds meet on one block about once
 * in 16,256 pairs; the four models share the one range, as the old split
 * (10.42 for the Pixel 2, 10.55 for the Brick) only kept one of each apart.
 *
 * The MACs: usb0's own is locally administered (02), four more bytes of the
 * hash, and 01. The computer's side is CABLEID_HOST_OUI and three of those
 * bytes, a globally administered address, for the phones: Linux's usbnet
 * (which drives NCM on Android too) names a cable network "usb0" when its
 * address is a locally administered one and "eth0" when it is not, and
 * Android 13 and 14 bring up only "eth" and digits (their Connectivity
 * module's config_ethernet_iface_regex; Android 15 takes "usb" too). So
 * with 02 there, the phone opened the cable's network but never asked for
 * an address, and File Transfer could not open on it.
 * The name: the device's id, a dash, and four hex digits of the hash
 * ("pixel2-4f2a"). It is answered on the cable alone (mdns.h): only the
 * computer at the cable's other end hears it, never a shared Wi-Fi network,
 * where a name that stays the same from network to network would let others
 * follow the handheld.
 *
 * The same value gives the TrimUI handhelds' built-in Wi-Fi its MAC address
 * (cableid_wlan_mac): their XR829 has none of its own. Each took one from
 * the kernel's /sys/class/sunxi_info serial, which Allwinner's SID driver
 * reads through a call to Allwinner's own secure monitor; the TF-A BL31
 * these handhelds boot has no such call and answers it SMC_UNK, so every
 * word read 0xffffffff, every Brick and Smart Pro had one address
 * (a6:60:ff:cd:8f:7a), and two of them could not link: hostapd turns away
 * a station with its own address, and each Link Cable host's name ends in
 * the address's last two bytes, so a Brick took another Brick's network
 * for its own.
 *
 * Where the serial comes from (cableid_serial): on a Rockchip SoC, the
 * chip's own id in its OTP (or eFuse), which the kernel reads through its
 * nvmem driver, made sixteen hex digits as Rockchip's U-Boot and kernel make
 * the board's serial from it (cableid_soc_id); elsewhere (the TrimUI
 * handhelds' sunxi), the boot loader's serial-number in the device tree.
 * Never that serial-number on a Rockchip SoC: plastron's U-Boot for the
 * RK3326 handhelds (ROCKNIX's rk3326-handheld_defconfig) builds no OTP
 * driver, and upstream's rockchip_cpuid_from_efuse then returns success
 * with nothing read, so misc_init_r made serial# from sixteen bytes of its
 * own stack: one value on every unit that boots that U-Boot build. The
 * Pixel 2s, R36Ss, R36S Plus and R36Hs of ten people's logs up to
 * 1.1.2-rc.3 all had eb6a74f80b58a3f6 there, so 10.42.106.177 on the
 * cable, the same MACs and the same name, while the kernel's own
 * rockchip-cpuinfo line ("Serial", from the OTP) was another on each unit;
 * with two on one computer, the computer gave a network to the first only.
 *
 * With none of those (no id the kernel can read, a serial of zeros or of
 * ones, which is a fuse block read as nothing, or a Rockchip SoC's), a
 * random value is made once and kept on the card
 * (.userdata/<device>/cable-id) and in /run, so the same card on the same
 * handheld keeps one address from start to start, and everything that asks
 * in one start gets the same.
 *
 * Who takes it from here: plastron's gadget scripts at boot (the MACs on
 * the gadget before anything can bind it, Developer Mode's address and the
 * udhcpd file) and the TrimUI handhelds' Wi-Fi script (the XR829's address
 * as its driver loads) through tools/cableid.c, and the launcher through
 * plat_cable_id (platform.h), whose plat_cable_addr every server for the
 * computer binds. The other end of a cable (the Link Cable's joiner) never
 * knows the host's address beforehand: it takes it from its own lease
 * (cableid_if_peer). tools/cableid-check.c holds all of it on the host. */
#ifndef ZYPEROS_CABLEID_H
#define ZYPEROS_CABLEID_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Where the kernel shows each nvmem device: a Rockchip SoC's OTP or eFuse,
 * with the chip's id, among them (cableid_soc_id) */
#define CABLEID_NVMEM "/sys/bus/nvmem/devices"
/* The boot loader's serial: U-Boot's serial# (sunxi's from the SID), which
 * its fdt_root writes into the device tree. The device tree's compatible,
 * in the same folder, says whether the SoC is a Rockchip one. */
#define CABLEID_DT_SERIAL "/sys/firmware/devicetree/base/serial-number"
/* The made one, when there is no serial: in the device's card folder, and
 * in /run for the rest of this start whatever the card allows */
#define CABLEID_KEEP_NAME "cable-id"
#define CABLEID_RUN_KEEP  "/run/zyperos-cable-id"
/* The cable's DHCP server's file, written at each start: the root is read
 * only, and its lease is the unit's own */
#define CABLEID_UDHCPD_CONF   "/run/udhcpd-cable.conf"
#define CABLEID_UDHCPD_LEASES "/tmp/udhcpd-cable.leases"
/* The network's prefix and mask: two ends, nothing else */
#define CABLEID_PREFIX "30"
#define CABLEID_MASK   "255.255.255.252"
/* A device id is at most this long: lower case letters and digits */
#define CABLEID_DEVICE_MAX 16
/* The first half of the computer's MAC address: unicast, globally
 * administered (the first byte's bits 0 and 1 clear), and given to no maker
 * in the IEEE's list as of 2026-12-21. The address never leaves the cable's
 * two ends. */
#define CABLEID_HOST_OUI "5c:5a:59"
/* What desk mode, the shots and the checks take for a serial
 * (ZYPEROS_DESK_SERIAL says another): 10.42.99.45 and "pixel2-4f2a" on a
 * Pixel 2 */
#define CABLEID_TEST_SERIAL "c0ffee0123001422"
/* Hashed before the serial: what is made here is this scheme's alone. A new
 * scheme takes a new prefix. */
#define CABLEID_SALT "zyperos-cable-v1:"
/* The same for the built-in Wi-Fi's own MAC address (cableid_wlan_mac), a
 * hash of its own: an address every network around hears, from which
 * neither the serial nor the cable's values can be had */
#define CABLEID_WLAN_SALT "zyperos-wlan-v1:"

typedef struct {
	char addr[16];        /* the handheld's, usb0's: "10.42.37.1" */
	char peer[16];        /* the computer's, udhcpd's lease: "10.42.37.2" */
	char dev_mac[18];     /* usb0's own (NCM's dev_addr) */
	char host_mac[18];    /* the computer's side of the link (host_addr) */
	char name[CABLEID_DEVICE_MAX + 8];   /* "pixel2-4f2a", without ".local" */
} cable_id;

/* Everything from `device` ("pixel2") and `serial` (its text, any line end
 * or spaces around it left out). False, and `out` empty, for a device id
 * that is not one or an empty serial. The same two always give the same. */
bool cableid_make(const char *device, const char *serial, cable_id *out);

/* The built-in Wi-Fi's MAC address for `serial` (the unit's value, as
 * cableid_serial gives it), "aa:bb:cc:dd:ee:ff": unicast and locally
 * administered (the first byte's bits 0 and 1 clear and set), the rest of
 * its six bytes from a SHA-256 of CABLEID_WLAN_SALT and the serial. For a
 * chip with no address of its own, which takes one as its driver loads:
 * the TrimUI handhelds' XR829 (plastron's board/brick init.d/wpa_supplicant
 * gives it as macaddr=, through tools/cableid). The same serial always
 * gives the same address. False, and `out` empty, for an empty serial or
 * `n` under 18. */
bool cableid_wlan_mac(const char *serial, char *out, size_t n);

/* The other end of `addr` on a /30 (`mask` "255.255.255.252"): the block's
 * second address for its first, the first for its second. False for any
 * other mask, or an address that is the block's own or its broadcast. */
bool cableid_other_end(const char *addr, const char *mask, char *out, size_t n);

/* `ifname`'s IPv4 address into `own` and the other end of its /30 into
 * `peer`: the Link Cable's joiner, whose address came from the other
 * handheld's udhcpd. NULL takes the first interface on a /30 (desk mode, a
 * computer on one handheld's cable). False with no address there, or not on
 * a /30. */
bool cableid_if_peer(const char *ifname, char *own, size_t on, char *peer, size_t pn);

/* udhcpd's file for `id`: usb0, the computer's one address, the /30, the
 * lease file `leases`. Its length, 0 when `n` is too small. */
size_t cableid_udhcpd_conf(const cable_id *id, const char *leases, char *out, size_t n);

/* The chip's own id on a Rockchip SoC, into `out` as sixteen hex digits:
 * the sixteen bytes of the "id" cell (the device tree's id@N or cpu-id@N
 * under a rockchip,*-otp or rockchip,*-efuse node) of the first such device
 * in `nvmem` (a folder as CABLEID_NVMEM, one folder a device, each with its
 * nvmem file and of_node), mixed and CRC'd as U-Boot's rockchip_cpuid_set
 * and the kernel's rockchip-cpuinfo make the board's serial from them, so it
 * is the value a U-Boot that reads the OTP gives as serial#. False, and
 * `out` empty, with no such device, a cell that is not sixteen bytes or
 * cannot be read, or one of all zeros or all ones. */
bool cableid_soc_id(const char *nvmem, char *out, size_t n);

/* The unit's value into `out`: the chip's id from `nvmem`
 * (cableid_soc_id; NULL for none), else the serial at `dt` unless it is no
 * unit's (all zeros or all ones, or a Rockchip SoC's, by the compatible
 * beside it), else the first of `keeps` (files) that has a made one, else a
 * new random one, kept in each of `keeps` that can take it. Two processes
 * making one at once keep the one written first (a link, which never
 * replaces a file) and both return it. False only when nothing at all could
 * be had. */
bool cableid_serial(const char *nvmem, const char *dt, const char *const *keeps, int nkeeps, char *out, size_t n);

/* `text` written to `path` whole: a file beside it, then a rename */
bool cableid_write(const char *path, const char *text);

/* SHA-256 (FIPS 180-4) of `n` bytes, for cableid_make and its check */
void cableid_sha256(const void *data, size_t n, uint8_t out[32]);

#endif
