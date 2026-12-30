# Agent Notes

`HpLj1000Print` is a host-based driver for the HP LaserJet 1000
(`03f0:0517`). The printer has no resident firmware after power-on. The
host uploads `sihp1000.img`, then sends PJL around a big-endian ZjStream
(`JZJZ`) of JBIG pages. `README.md` describes the user-facing behavior;
keep it in sync with every behavior, command, or packaging change.

## Layout

- `liblj1000/`: shared C library for paper geometry, halftone, JBIG,
  PJL, ZjStream, and the print-job sequence.
- `liblj1000/usb_libusb.c`: Linux USB backend for the host tool.
- `host/lj1000-print`: Linux bring-up tool (`status`, `firmware`,
  `print-test`).
- `jni/hplj1000_jni.c` and `Native.kt`: JNI wrappers around `liblj1000`.
- `UsbPrinter.kt`: Android USB host I/O, firmware upload, and PJL
  status.
- `PrintEngine.kt`: PDF raster, JBIG job build, and USB delivery.
- `HpLj1000PrintService.kt`: system `PrintService` and printer
  discovery.
- `CliPrintActivity.kt`: headless print and raster dump.
- `firmware/sihp1000.img` and `assets/sihp1000.img`: the same firmware
  image. Keep both copies identical.
- `third_party/jbigkit/`: imported JBIG-KIT encoder. Keep its GPL
  notices.

## Protocol invariants

- USB uses printer-class interface 7, bulk OUT `0x01`, and bulk IN
  `0x81`. `GET_DEVICE_ID` is control request `0xA1`, `bRequest=0`.
- A cold IEEE-1284 ID has no `FWVER:`. Upload `sihp1000.img` unchanged
  in 4096-byte chunks, wait 4000 ms, then poll `GET_DEVICE_ID` until
  `FWVER:` appears. Firmware is volatile across power-off.
- After a USB re-enumeration, open a fresh device handle. A stale
  handle fails `GET_DEVICE_ID`.
- Bulk IN often completes with length 0 while the printer is idle.
  Ignore those completions and keep reading until data arrives or the
  timeout expires.
- PJL replies end with form-feed `0x0C`. Drain leftover IN data before
  the next query. Use `CODE=`, not `ONLINE=`, as the machine state.
- Ready is `CODE=10001`. Busy is `10002`. Initializing is `10003`.
  Paper-out is `11000`. Cover open is `40021`. Jam is `40022` or
  `40023`.
- `CODE=11000` can stay latched after paper is reloaded. Recovery needs
  a power cycle and another firmware upload.
- ZjStream integers are big-endian. Magic is `JZJZ`. Every chunk has a
  16-byte header with signature `0x5A5A` at offset 14.
- A job is start-doc, one or more pages, then end-doc. Each page is
  start-page, JBIG BIH, JBIG BID, end-JBIG, end-page.
- Start-doc items are `0=0` and `2=1`. Start-page items are `3` paper,
  `4` copies `1`, `5` source `7`, `7` planes `1`, `8`/`9` dpi, `12`/`17`
  width, `13`/`18` height, `16` bpp `1`, `22` RET `1`, `23` EconoMode
  `0`. Item order does not matter.
- Type-5 payload is BID only, with no BIH. Pad the chunk to a multiple
  of 16 bytes with `0x00`.
- After the last USB write, wait for `@PJL ECHO ENDDOCPORT`, then keep
  the USB session open until the engine has gone busy or reported
  `JOB START` / `JOB END`, and only then accept `CODE=10001`. The first
  `10001` after `ENDDOCPORT` can arrive before printing starts.
- A completion wait that times out is a failed job, even if the last
  status is `CODE=10001`. Keep unsolicited USTATUS from bulk IN; a
  status query must not discard `JOB START`.
- If the last sheet leaves the tray after a successful page, `CODE=11000`
  is paper-out for the next job. Do not fail the job that already printed.
- Split type-5 BID data into chunks of at most 64 KiB, matching the
  Windows buffer size.
- Default 600 dpi rasters are Letter `4896x6368` and A4 `4736x6816`.
  Align width and height down to a multiple of 32. Set bit means black.
  MSB is the leftmost pixel.
- JBIG uses `JBG_ILEAVE | JBG_SMID`, options
  `JBG_LRLTWO | JBG_TPDON | JBG_TPBON | JBG_DPON`, `L0=128`, `Mx=0`,
  `My=0`. JBIG-KIT emits ATMOVE (`FF 06`) when `Mx` is non-zero, and
  this printer stops decoding at that marker. Reject any BID that
  still contains `FF 06`.

## Android invariants

- `PrintJob.getInfo()`, `PrintJob.getDocument()`, and
  `PrintDocument.getData()` must run on the main thread. Snapshot those
  values before handing work to a background executor.
- The spooler PDF descriptor is a pipe. Copy it to a seekable cache
  file before `PdfRenderer`.
- `PdfRenderer` with a null transform fits the whole page to the
  destination bitmap. Render at the printable raster size, not at
  72 dpi.
- Honor `PrintAttributes` landscape by rasterizing to a swapped bitmap
  and rotating it onto the portrait printer raster. The engine still
  feeds portrait A4 or Letter.
- After firmware upload or USB re-enumeration, close and reopen the
  device before `GET_DEVICE_ID`. Retry a failed ID query.
- Enable the print service in Settings. USB permission is per attach.
  After a power cycle the printer is a new USB device and needs
  permission again.
- `adb shell cmd print` cannot start a job. Use the system dialog or
  `CliPrintActivity`.
- `--ez dump true` rasterizes into the app cache and skips USB. Use
  that to check page content without feeding paper.

## Live status

- Single-page host `print-test` jobs have printed at A4 600 dpi,
  Letter 600 dpi, and A4 300 dpi.
- `Mx=0` closed the ATMOVE truncation. Page 1 can keep the bars and
  footer.
- Job completion, post-job paper-out, USB reopen, landscape, and 64 KiB
  BID splits are implemented. A timeout that never saw the engine run
  must fail the job. Confirm completion stays open until the sheet
  ejects and finishes well under 60 seconds.
- `CODE=11000` still latches after paper is reloaded. Recovery needs a
  power cycle and another firmware upload.

## Workflow

- Host unit tests: `make test` in this repository. They do not need
  the printer.
- Host printer checks need the LaserJet 1000 on USB and a firmware
  path. Prefer `print-test` for a one-page bring-up sheet.
- Format C with clang-format and Kotlin with ktfmt before committing.
- Every new file starts with the SPDX header used by the existing
  files.
- Do not reuse HPLIP for this printer. Its ZjStream path and JBIG
  plugin do not match the live job.

## Commit conventions

- Subject: `<area>: <imperative summary>`, using the prefixes already
  in `git log` (`HpLj1000Print`, `liblj1000`, `jbigkit`, `firmware`).
- Body: why first, then what, wrapped at 72 columns.
- End every AI-assisted commit with these trailers, in this order:

  ```
  Assisted-by: LLM
  Assisted-by: <Agent>:<Model ID>
  ```
