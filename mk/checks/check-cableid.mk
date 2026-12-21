CHECKS += check-cableid
#@ handhelds
#| each handheld's own address, MACs and name on its USB cable (src/cableid.c): one serial always
#| the same for every handheld in config/handhelds, two serials (sixteen of one batch too) two of
#| each, every block a /30 in 10.42.2-255; all of it from SHA-256 (FIPS 180-4's vectors) of a fixed
#| prefix and the serial, none of the serial's own digits in the name;
#| the computer's MAC a globally administered one, so an Android 13 or 14 phone names the network eth0
#| and brings it up;
#| on a Rockchip SoC the chip's own id from its OTP or eFuse through the kernel's nvmem (a pretend
#| one), made the serial Rockchip's U-Boot and kernel make of it, two dies two serials, never a sunxi
#| SID or a block of zeros or ones, and taken before the device tree's serial, which a Rockchip SoC's
#| never gives (plastron's U-Boot puts one value in every RK3326 unit's): two units with that one serial
#| two addresses from the boot helper;
#| with no serial (or one of zeros or ones) one random value kept on the card and in /run, two at
#| once keeping one; the built-in Wi-Fi's MAC address from the same value (the TrimUI handhelds'
#| XR829), one serial one address, two serials two, sixteen of one batch sixteen with sixteen last two bytes (the Link Cable
#| host's name), unicast and locally administered, from SHA-256 of its own prefix and the serial;
#| and the boot helper (tools/cableid.c) saying what the launcher says
