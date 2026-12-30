# HP LaserJet 1000 print driver

Host-based driver for the HP LaserJet 1000 (`03f0:0517`). The printer needs
`firmware/sihp1000.img` after every power cycle, then PJL plus ZjStream.

This repository contains:

- `liblj1000`: USB printer-class I/O, firmware upload, PJL, ZjStream, raster, JBIG
- `host/lj1000-print`: Linux bring-up tool
- Android `PrintService` app `HpLj1000Print`

Protocol details live in the companion notes used to write this driver.
Agent notes are in `AGENTS.md`.

## Android command-line print

The system print dialog is still the normal path. For a headless job,
copy a PDF where the app can read it and start `CliPrintActivity`:

```
adb push job.pdf /data/local/tmp/lj1000-job.pdf
adb shell am start -W -n org.lineageos.hplj1000print/.CliPrintActivity \
  --es path /data/local/tmp/lj1000-job.pdf \
  --es paper a4 --ei dpi 600 --ei copies 1
adb shell cat /data/data/org.lineageos.hplj1000print/files/cli-print-result.txt
```

`--ez dump true` rasterizes the PDF into the app cache and skips USB.
`adb shell cmd print` cannot start a job.
