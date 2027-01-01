# Changelog

What changes for those who use the firmware.  The commits have the details and the measurements.

## 7.2.240.96

- **Longer groups at 20 MHz.**  A group of frames made by the chip for an 802.11n client lasted 1.6 ms at
  most, 16 frames with two streams.  With the access time that OpenWrt sets (2 ms), one group goes at a
  time, and much of the air was lost between them.  It may now last 3 ms.  The limits at 40 MHz are the
  same as before.
- Measured on a busy channel at 2.4 GHz, two streams, one client: 26.5 to 27.0 Mbit/s before, 32.6 to 32.8
  now.  Two clients at once: 45 Mbit/s in all before, 54 now (medians of 6 runs that vary a lot).

## 7.2.240.95

- **RTS when it is needed.**  When a client does not answer a group of frames, the firmware sends an RTS
  before the next ones, so that the neighbours that do not hear the router keep quiet.  It stops 4 s after
  the last loss.  No setting, and the RTS threshold of the host still works.  Only for the sessions that
  the firmware runs itself (`soft_ampdu` of the driver).
- **A phone that sleeps gets its frames.**  A client in power save asks for its frames one by one.  A
  frame that had been lost once stayed in the firmware until the client woke up, and its requests got no
  answer: the traffic could stop for tens of seconds.  Each request now gets one of them.  Only for the
  sessions that the firmware runs itself.  Not tried on air yet.
- **No more frame sent for nothing, before all the others.**  When a client dozed just after it had lost a
  frame, the firmware went on with the new ones, past the window of 64 frames that both sides agreed on.
  The client gave the lost frame up, and the firmware sent it again and again when the client was back: all
  the traffic waited, that of the other client too, for a second or more.
- **A rate that nobody answers is given up at once.**  About once a second the firmware tries a faster rate.
  At 2.4 GHz it wanted 32 to 145 frames to judge it, at 5 GHz 4 to 20: a far client got nothing for 0.1 s to
  0.2 s each time.  Two groups without an answer are now enough.
  In 8 minutes, a far client was without an answer for 9.8 s before, and 0.6 s after.
- **Longer groups behind an RTS.**  The number of frames in a group is computed from the rate: 5 ms of air
  with an RTS, 2.5 ms without.  It takes the place of a table of Marvell's (48 bytes), and never goes
  beyond what the client says it can receive.
- Measured on a busy channel at 2.4 GHz, two clients, medians of 8 slices of 8 s each, taken in turn:
  15.1 Mbit/s without RTS, 21.3 with this version, 21.4 with an RTS before every group.

## 7.2.240.82

- The firmware sends the lost frames of two sessions again by itself, in place of the chip, whose requests
  made distant clients drop frames.
