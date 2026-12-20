/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * What the drive tells a computer it is: the LUN's SCSI inquiry, which a
 * computer shows as the disk's name (Disk Utility, Device Manager, lsblk, an
 * image writer's list). The kernel takes the string as it is, padded to 28
 * characters, and answers INQUIRY with its first 8 as the vendor, the next
 * 16 as the product and the last 4 as the revision (f_mass_storage's
 * fsg_store_inquiry_string and do_inquiry, on the 4.9 and the 7.1 kernels
 * alike), so a vendor shorter than 8 is padded by hand.
 *
 * The first LUN is the card's games partition (device.h's DEV_PART), never the
 * card: it has no partition table and no system partitions, so the product
 * says what it is. The handheld itself is named by the gadget's own product
 * string (its usbgadget script), the same on every handheld here.
 *
 * ZyperOS Installer knows a handheld's Flash Drive by the vendor, and never
 * writes a card image onto it (apps/installer/src-tauri/src/cards.rs,
 * FLASH_DRIVE_VENDOR, held to this file by its tests). Keep it ZyperOS.
 */
#ifndef USBDRIVE_INQUIRY_H
#define USBDRIVE_INQUIRY_H

#define INQUIRY_VENDOR   "ZyperOS"
#define INQUIRY_PRODUCT  "Games partition"
/* vendor (8, padded) + product (16); no revision */
#define INQUIRY "ZyperOS Games partition"

/* The second card's drive (luns.h's lun.1, on a handheld with a second card
 * slot: second.h): the same vendor, so the installer refuses it too, and a
 * product of its own, so the computer tells the two drives apart. Its
 * partition, or the whole card when the handheld could not read it, with
 * nothing of ZyperOS's on it. */
#define INQUIRY_SECOND_PRODUCT "Second card"
#define INQUIRY_SECOND "ZyperOS Second card"

#endif
