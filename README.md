# Open firmware for the Marvell 88W8864

An open-source replacement for the closed firmware of the Marvell (now NXP) 88W8864
802.11ac radio, the chip in the Linksys WRT1900AC v1 and similar boards.  It is loaded
by the Linux `mwlwifi` driver in place of `88W8864.bin` and speaks the same host
interface.  It is developed and tested with a fork of `mwlwifi` (mesh hardware crypto,
open-firmware support); the upstream driver has not been tested with it.

Release 7.2.240.43.  The image is built from this tree alone: no part of the original
firmware is needed or included.

## What works

Tested on a WRT1900AC v1 (OpenWrt, `mwlwifi`):

- access point, both bands, several BSS per radio, HT40 / VHT80;
- station (client) mode, WDS (4-address) on the AP and the station side;
- 802.11s mesh with hardware CCMP for management and data frames;
- TX/RX block-ack (window 64), rate adaptation, temperature reading.

From 7.2.240.40 on, the null frames of the host are sent, so that hostapd can tell a silent
client from one that has gone.

Use 7.2.240.41 or later for a mesh.  Before it, the group key of a peer could take the
place of the pairwise key of another one: the link was up, but nothing that peer sent to
this router alone was understood, until the next peering.

`per_sta_vif` and VLAN interfaces need 7.2.240.42 or later: mac80211 encrypts their group
frames itself, and the radio encrypted them once more.

From 7.2.240.43 on, `iw set bitrates` also holds for the HT rates of an 802.11ac station.

Measured on the test bench (TCP, iperf3): mesh 5 GHz VHT80 about 350 Mbit/s each way,
mesh 2.4 GHz about 31 / 23 Mbit/s, station 2.4 GHz about 33 / 28 Mbit/s.

## Build

Requirements: `make`, `python3` and the `arm-none-eabi` GNU toolchain (tested with
gcc 14.2).

```sh
make            # build 88W8864.bin
make check      # compare it with release.md5
make test       # run the tests on it, in an emulator (needs the Python module unicorn)
```

The build is reproducible bit for bit with the toolchain above; the CI
(`.github/workflows/build.yml`) checks it on every push and keeps the image as an
artifact.

`make` runs `python3 tools/patch_stock_os2.py - 88W8864.bin build8`; the argument `-` means
"no original image": the image is built from `os/` only.
Install the result as `/lib/firmware/mwlwifi/88W8864.bin` and cold-boot the board (a
driver reload does not reload the chip).

## Layout

| Path | Content |
|---|---|
| `os/` | the firmware: C and assembly sources |
| `os/data/` | hardware tables (see below) |
| `maps/` | pinned placement of every function and object in the image |
| `tools/` | the builder: compiles, links, places and frames the image for the chip's boot ROM |

The builder's name and its many steps come from the history of the project, which
replaced the original firmware one function at a time; `build8` is the current,
fully open image.  A branch to the open function is still left at many of the
addresses the original firmware used for its functions (no source calls them by
address any more); the boot ROM of the chip also rewrites four code words at fixed
addresses, which the placement keeps clear.

## Hardware tables

`os/data/` holds register and calibration values (RF, MAC, SoC initialisation and the
RF filter / PLL calibration table).  They describe the chip, not the firmware's logic,
and were extracted from the original firmware image (the calibration table as its boot
code expands it into memory).  Marvell's redistribution terms for its firmware are
included as `Marvell_license.txt`.

## License

GPL-2.0, see `LICENSE`.  `Marvell_license.txt` covers the hardware tables above.

