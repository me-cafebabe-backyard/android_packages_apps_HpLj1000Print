# HP LaserJet 1000 print driver

Host-based driver for the HP LaserJet 1000 (`03f0:0517`). The printer needs
`firmware/sihp1000.img` after every power cycle, then PJL plus ZjStream.

This repository contains:

- `liblj1000`: USB printer-class I/O, firmware upload, PJL, ZjStream, raster, JBIG
- `host/lj1000-print`: Linux bring-up tool
- Android `PrintService` app `HpLj1000Print`

Protocol details live in the companion notes used to write this driver.
