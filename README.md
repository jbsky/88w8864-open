# Open firmware for the Marvell 88W8864

An open-source replacement for the closed firmware of the Marvell (now NXP) 88W8864
802.11ac radio, the chip in the Linksys WRT1200AC, WRT1900AC (v1 and v2) and WRT1900ACS.
It is loaded by the Linux `mwlwifi` driver in place of `88W8864.bin` and speaks the same
host interface.

Release 7.2.240.96 ([what changed](CHANGELOG.md)).  The image is built from this tree alone: no part of the original
firmware is needed.  Its tables of hardware values come from there (see below).

It runs in daily use on a WRT1900AC v1, and on a WRT1900AC v2 as an access point.  7.2.240.95 was also
tried on a WRT1900ACS, as an access point on both bands: about the speed of Marvell's at 5 GHz, not
compared at 2.4 GHz.  Reports from the WRT1200AC are welcome.  The driver loads the firmware at each
start: to go back to Marvell's, put its file in place again.

## What works

Tried on a WRT1900AC v1 (OpenWrt 25.12) with the driver of the branch
[`open-firmware`](https://github.com/jbsky/mwlwifi/tree/open-firmware), at 5 GHz, with a
Qualcomm QCA9984 at the other end: of 70 checks, 42 pass, 3 fail and 25 do not apply to this chip or
to this bench (7.2.240.96, 1 January 2027).  The three: the transmit power (see the limits), and two that
say nothing of the router, HT40- and a channel switch, because that client has to stay on its channel.

| | |
|---|---|
| Access point | up to 16 BSS per radio, hidden name, WMM parameters, power save of the clients |
| Client | joins another access point |
| 4 addresses (WDS) | access point and client |
| 802.11s mesh | encrypted by the chip, beside access points |
| Ciphers | none, TKIP, CCMP-128; WPA, WPA2, both at once, WPA3 (SAE), WPA2-Enterprise |
| 802.11w | AES-128-CMAC |
| Renewed keys | group and pairwise, under traffic |
| Widths | 20 and 40 MHz; 80 MHz at 5 GHz; 802.11a only |
| Rates | block ack, rate adaptation, one to three antennas |
| For the administrator | scan with the access point up, survey, monitor interface, temperature |

At 2.4 GHz the same router carries encrypted meshes in service, but it did not go through
this series.

The driver matters.  The hardware encryption of a mesh, the beacons made by mac80211 and
the fate of each frame given back to mac80211 need the branch above; the upstream driver
has not been tested with this firmware.

Use 7.2.240.41 or later for a mesh.  Before it, the group key of a peer could take the
place of the pairwise key of another one: the link was up, but nothing that peer sent to
this router alone was understood, until the next peering.

`per_sta_vif` and VLAN interfaces need 7.2.240.42 or later: mac80211 encrypts their group
frames itself, and the radio encrypted them once more.  The driver has to say which frames these
are: the one of the branch above does not do it yet.

From 7.2.240.43 on, `iw set bitrates` also holds for the HT rates of an 802.11ac station.

### Limits

- **At 2.4 GHz, a far phone slows down a lot beside a near client.**  Seen here: 6 to
  7 Mbit/s alone, 1 Mbit/s while a near client downloads.  When a frame of an aggregate is
  lost, the chip asks the client to give it up, and TCP slows down.  From 7.2.240.82 on the
  firmware can prevent this for two clients: see below.
- **No CCMP-256 nor GCMP**, and none of the 802.11w ciphers that go with them: the chip is not
  announced with them.  WPA3 works, with CCMP.
- **Four aggregation sessions per radio at a time**, for all the clients and mesh peers together.  The
  traffic beyond goes frame by frame, much slower: 75 Mbit/s where the others get 320 to 460.  The driver
  of the branch above gives it the place of a session without traffic for 5 seconds.
- **The transmit power** comes from the calibration data of the router: a setting made with
  `iw` or LuCI changes nothing.
- **TKIP** is held to 54 Mbit/s by the 802.11n standard, and deprecated: use CCMP.
- **Not tried**: radar channels.

### Lost frames at 2.4 GHz

From 7.2.240.82 on, the firmware can send the lost frames of an aggregate again itself, in
place of the chip.  It does so for an access point at 2.4 GHz when the driver asks for it:
the parameter `soft_ampdu` of the `mwlwifi` module, in a driver that has it, on by default
there.  A change counts for the sessions that open afterwards.

The two modes in turn for an hour, on a WRT1900AC v1 (TCP, two clients downloading at once,
Mbit/s, means of 12 minutes per mode):

| | far client, chip | far client, firmware | other client, chip | other client, firmware |
|---|---|---|---|---|
| beside a near one (1 stream) | 4.0 | 6.3 | 10.7 | 12.4 |
| beside a fast one (3 streams) | 4.5 | 4.9 | 41.0 | 46.4 |

- That far client is a USB stick under Linux.  A far phone gains more, at the expense of the
  near client: 2.2 to 10.7 Mbit/s, and 18.7 to 14.1 for the near one (six runs of 25 s per
  mode).  Beside the fast client: 2.7 to 7.1, and 69 to 54 for the fast one (four runs).
- Those figures are from 7.2.240.82.  Since 7.2.240.95 the firmware also sends an RTS before a
  group when the last ones got no answer, and then makes the groups longer.  With a near client
  and a phone at -70 dBm, both downloading, medians of ten slices of 10 s per mode, in two runs of a bench build:
  23.0 and 22.5 Mbit/s in all without RTS, 29.0 and 28.5 with it (the phone alone: 7.3 to 8.2,
  and 7.3 to 7.9).  In another run the same phone stayed near 1 Mbit/s in both modes: it lost
  frames that it had acknowledged.  The reason is not known.
- Two clients at a time.  A third one can take the place of a silent or a nearer one; the
  others stay with the chip, as does a client faster than 75 Mbit/s.
- The processor of the router works more: 12 % in place of 7 %, and 15 % in place of 12 %.
- The measurements are from one router, a WRT1900AC v1.

Measured on the test bench (TCP, iperf3, 5 GHz, a client with 3 streams):

| | to the client | from the client |
|---|---|---|
| Access point, 80 MHz, CCMP | 456 to 482 Mbit/s | 477 to 486 Mbit/s |
| Access point, 40 MHz (802.11ac) | 341 Mbit/s | 266 Mbit/s |
| Access point, 20 MHz (802.11ac) | 177 Mbit/s | 115 Mbit/s |
| Mesh, 80 MHz, encrypted | 495 Mbit/s | 475 Mbit/s |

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

`make` runs `python3 tools/patch_stock_os2.py - 88W8864.bin build14`; the argument `-` means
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
replaced the original firmware one function at a time; `build14` is the current,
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

