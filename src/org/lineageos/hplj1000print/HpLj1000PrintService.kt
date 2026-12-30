/*
 * SPDX-FileCopyrightText: The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

package org.lineageos.hplj1000print

import android.app.PendingIntent
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.graphics.Bitmap
import android.graphics.Color
import android.graphics.pdf.PdfRenderer
import android.hardware.usb.UsbDevice
import android.hardware.usb.UsbManager
import android.os.Handler
import android.os.Looper
import android.os.ParcelFileDescriptor
import android.print.PrintAttributes
import android.print.PrintJobInfo
import android.print.PrinterCapabilitiesInfo
import android.print.PrinterId
import android.print.PrinterInfo
import android.printservice.PrintJob
import android.printservice.PrintService
import android.printservice.PrinterDiscoverySession
import android.util.Log
import java.io.File
import java.util.concurrent.Executors

class HpLj1000PrintService : PrintService() {
    private val mainHandler = Handler(Looper.getMainLooper())
    private val executor = Executors.newSingleThreadExecutor()
    private val usb by lazy { UsbPrinter(this) }

    override fun onCreatePrinterDiscoverySession(): PrinterDiscoverySession {
        return Session()
    }

    override fun onPrintJobQueued(printJob: PrintJob) {
        printJob.start()
        val info = printJob.info
        val document = printJob.document.data
        executor.execute {
            try {
                deliver(info, document)
                mainHandler.post { printJob.complete() }
            } catch (e: Exception) {
                Log.e(TAG, "print failed", e)
                mainHandler.post { printJob.fail(e.message ?: getString(R.string.error_print)) }
            }
        }
    }

    override fun onRequestCancelPrintJob(printJob: PrintJob) {
        printJob.cancel()
    }

    private fun deliver(info: PrintJobInfo, document: ParcelFileDescriptor?) {
        val device =
            usb.findDevice() ?: throw IllegalStateException(getString(R.string.error_no_printer))
        if (!usb.hasPermission(device)) {
            requestPermission(device)
            throw IllegalStateException(getString(R.string.error_usb_permission))
        }
        val attrs = info.attributes
        val dpi = attrs.resolution?.horizontalDpi ?: 600
        val paper =
            if (attrs.mediaSize?.id == PrintAttributes.MediaSize.NA_LETTER.id) {
                Native.PAPER_LETTER
            } else {
                Native.PAPER_A4
            }
        val copies = info.copies.coerceAtLeast(1)
        val raster =
            Native.paperRaster(paper, if (dpi <= 300) 300 else 600)
                ?: throw IllegalStateException("unsupported paper or dpi")
        val width = raster[0]
        val height = raster[1]
        val pfd = document ?: throw IllegalStateException("missing print document")
        val pages = renderPages(pfd, width, height, copies)
        val zjs =
            Native.buildZjsJob(
                paper,
                if (dpi <= 300) 300 else 600,
                pages.toTypedArray(),
                IntArray(pages.size) { width },
                IntArray(pages.size) { height },
            ) ?: throw IllegalStateException("ZjStream encode failed")

        usb.open(device)?.use { session ->
            session.ensureFirmware()
            val ready = session.waitReady(20000)
            if (ready != UsbPrinter.CODE_READY) {
                throw IllegalStateException(statusMessage(ready))
            }
            session.drain()
            session.writeAll(Native.pjlPreamble() ?: throw IllegalStateException("PJL preamble"))
            session.writeAll(zjs)
            session.writeAll(Native.pjlTrailer() ?: throw IllegalStateException("PJL trailer"))
            if (!session.waitEndDoc(30000)) {
                throw IllegalStateException(getString(R.string.error_print))
            }
            val done = session.waitReady(30000)
            if (done != UsbPrinter.CODE_READY) {
                throw IllegalStateException(statusMessage(done))
            }
        } ?: throw IllegalStateException(getString(R.string.error_no_printer))
    }

    private fun renderPages(
        pfd: ParcelFileDescriptor,
        width: Int,
        height: Int,
        copies: Int,
    ): List<ByteArray> {
        val pages = mutableListOf<ByteArray>()
        val seekable = copyToSeekablePdf(pfd)
        PdfRenderer(seekable).use { renderer ->
            for (i in 0 until renderer.pageCount) {
                renderer.openPage(i).use { page ->
                    val bitmap = Bitmap.createBitmap(width, height, Bitmap.Config.ARGB_8888)
                    bitmap.eraseColor(Color.WHITE)
                    page.render(bitmap, null, null, PdfRenderer.Page.RENDER_MODE_FOR_PRINT)
                    val gray = ByteArray(width * height)
                    val pixels = IntArray(width * height)
                    bitmap.getPixels(pixels, 0, width, 0, 0, width, height)
                    for (p in pixels.indices) {
                        val c = pixels[p]
                        val r = Color.red(c)
                        val g = Color.green(c)
                        val b = Color.blue(c)
                        gray[p] = ((r * 30 + g * 59 + b * 11) / 100).toByte()
                    }
                    bitmap.recycle()
                    repeat(copies) { pages.add(gray) }
                }
            }
        }
        seekable.close()
        return pages
    }

    private fun copyToSeekablePdf(pfd: ParcelFileDescriptor): ParcelFileDescriptor {
        val tmp = File.createTempFile("lj1000", ".pdf", cacheDir)
        ParcelFileDescriptor.AutoCloseInputStream(pfd).use { input ->
            tmp.outputStream().use { output -> input.copyTo(output) }
        }
        tmp.deleteOnExit()
        return ParcelFileDescriptor.open(tmp, ParcelFileDescriptor.MODE_READ_ONLY)
    }

    private fun requestPermission(device: UsbDevice) {
        val usbManager = getSystemService(UsbManager::class.java)
        val intent =
            PendingIntent.getBroadcast(
                this,
                0,
                Intent(ACTION_USB_PERMISSION),
                PendingIntent.FLAG_IMMUTABLE,
            )
        usbManager.requestPermission(device, intent)
    }

    private fun statusMessage(code: Int): String {
        return when (code) {
            UsbPrinter.CODE_PAPER -> getString(R.string.error_paper)
            UsbPrinter.CODE_COVER -> getString(R.string.error_cover)
            UsbPrinter.CODE_JAM,
            UsbPrinter.CODE_JAM_ALT -> getString(R.string.error_jam)
            else -> getString(R.string.error_print)
        }
    }

    private inner class Session : PrinterDiscoverySession() {
        private val receiver =
            object : BroadcastReceiver() {
                override fun onReceive(context: Context, intent: Intent) {
                    publish()
                }
            }
        private var registered = false

        override fun onStartPrinterDiscovery(priorityList: MutableList<PrinterId>) {
            if (!registered) {
                val filter =
                    IntentFilter().apply {
                        addAction(UsbManager.ACTION_USB_DEVICE_ATTACHED)
                        addAction(UsbManager.ACTION_USB_DEVICE_DETACHED)
                        addAction(ACTION_USB_PERMISSION)
                    }
                registerReceiver(receiver, filter, RECEIVER_NOT_EXPORTED)
                registered = true
            }
            publish()
        }

        override fun onStopPrinterDiscovery() {}

        override fun onValidatePrinters(printerIds: MutableList<PrinterId>) {
            publish()
        }

        override fun onStartPrinterStateTracking(printerId: PrinterId) {
            publish()
        }

        override fun onStopPrinterStateTracking(printerId: PrinterId) {}

        override fun onDestroy() {
            if (registered) {
                unregisterReceiver(receiver)
                registered = false
            }
        }

        private fun publish() {
            val device = usb.findDevice()
            val printerId = generatePrinterId(PRINTER_LOCAL_ID)
            if (device == null) {
                removePrinters(listOf(printerId))
                return
            }
            if (!usb.hasPermission(device)) {
                requestPermission(device)
            }
            val caps =
                PrinterCapabilitiesInfo.Builder(printerId)
                    .addMediaSize(PrintAttributes.MediaSize.ISO_A4, true)
                    .addMediaSize(PrintAttributes.MediaSize.NA_LETTER, false)
                    .addResolution(PrintAttributes.Resolution("600dpi", "600 dpi", 600, 600), true)
                    .addResolution(PrintAttributes.Resolution("300dpi", "300 dpi", 300, 300), false)
                    .setColorModes(
                        PrintAttributes.COLOR_MODE_MONOCHROME,
                        PrintAttributes.COLOR_MODE_MONOCHROME,
                    )
                    .setDuplexModes(
                        PrintAttributes.DUPLEX_MODE_NONE,
                        PrintAttributes.DUPLEX_MODE_NONE,
                    )
                    .setMinMargins(PrintAttributes.Margins.NO_MARGINS)
                    .build()
            val status =
                if (usb.hasPermission(device)) PrinterInfo.STATUS_IDLE
                else PrinterInfo.STATUS_UNAVAILABLE
            val info =
                PrinterInfo.Builder(printerId, getString(R.string.printer_name), status)
                    .setCapabilities(caps)
                    .build()
            addPrinters(listOf(info))
        }
    }

    companion object {
        private const val TAG = "HpLj1000Print"
        private const val PRINTER_LOCAL_ID = "usb-hp-lj1000"
        const val ACTION_USB_PERMISSION = "org.lineageos.hplj1000print.USB_PERMISSION"
    }
}
