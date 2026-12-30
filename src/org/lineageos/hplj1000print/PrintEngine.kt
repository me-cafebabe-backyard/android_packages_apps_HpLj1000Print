/*
 * SPDX-FileCopyrightText: The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

package org.lineageos.hplj1000print

import android.content.Context
import android.graphics.Bitmap
import android.graphics.Color
import android.graphics.pdf.PdfRenderer
import android.os.ParcelFileDescriptor
import android.util.Log
import java.io.File

class PrintEngine(private val context: Context) {
    private val usb = UsbPrinter(context)

    fun printPdf(
        document: ParcelFileDescriptor,
        paper: Int,
        dpi: Int,
        copies: Int,
        dumpRaster: Boolean,
    ) {
        val jobDpi = if (dpi <= 300) 300 else 600
        val raster =
            Native.paperRaster(paper, jobDpi)
                ?: throw IllegalStateException("unsupported paper or dpi")
        val width = raster[0]
        val height = raster[1]
        val pages = renderPages(document, width, height, copies.coerceAtLeast(1), dumpRaster)
        if (dumpRaster) {
            return
        }
        val device =
            usb.findDevice()
                ?: throw IllegalStateException(context.getString(R.string.error_no_printer))
        if (!usb.hasPermission(device)) {
            throw IllegalStateException(context.getString(R.string.error_usb_permission))
        }
        val zjs =
            Native.buildZjsJob(
                paper,
                jobDpi,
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
                throw IllegalStateException(context.getString(R.string.error_print))
            }
            val done = session.waitReady(30000)
            if (done != UsbPrinter.CODE_READY) {
                throw IllegalStateException(statusMessage(done))
            }
        } ?: throw IllegalStateException(context.getString(R.string.error_no_printer))
    }

    fun renderPages(
        pfd: ParcelFileDescriptor,
        width: Int,
        height: Int,
        copies: Int,
        dumpRaster: Boolean,
    ): List<ByteArray> {
        val pages = mutableListOf<ByteArray>()
        val seekable = copyToSeekablePdf(pfd)
        PdfRenderer(seekable).use { renderer ->
            Log.i(TAG, "pdf pages=${renderer.pageCount} raster=${width}x$height")
            for (i in 0 until renderer.pageCount) {
                renderer.openPage(i).use { page ->
                    Log.i(TAG, "pdf page $i size=${page.width}x${page.height}")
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
                    logInk(i, gray, width, height)
                    if (dumpRaster) {
                        writePgm(File(context.cacheDir, "cli-page-$i.pgm"), gray, width, height)
                    }
                    repeat(copies) { pages.add(gray) }
                }
            }
        }
        seekable.close()
        return pages
    }

    private fun copyToSeekablePdf(pfd: ParcelFileDescriptor): ParcelFileDescriptor {
        val tmp = File.createTempFile("lj1000", ".pdf", context.cacheDir)
        ParcelFileDescriptor.AutoCloseInputStream(pfd).use { input ->
            tmp.outputStream().use { output -> input.copyTo(output) }
        }
        tmp.deleteOnExit()
        return ParcelFileDescriptor.open(tmp, ParcelFileDescriptor.MODE_READ_ONLY)
    }

    private fun logInk(page: Int, gray: ByteArray, width: Int, height: Int) {
        var first = -1
        var last = -1
        for (y in 0 until height) {
            val row = y * width
            var ink = false
            for (x in 0 until width) {
                if ((gray[row + x].toInt() and 0xff) < 250) {
                    ink = true
                    break
                }
            }
            if (ink) {
                if (first < 0) {
                    first = y
                }
                last = y
            }
        }
        Log.i(TAG, "raster page $page ink rows $first..$last of $height")
    }

    private fun writePgm(file: File, gray: ByteArray, width: Int, height: Int) {
        file.outputStream().use { out ->
            out.write("P5\n$width $height\n255\n".toByteArray())
            val unsigned = ByteArray(gray.size)
            for (i in gray.indices) {
                unsigned[i] = gray[i]
            }
            out.write(unsigned)
        }
        Log.i(TAG, "wrote ${file.absolutePath}")
    }

    private fun statusMessage(code: Int): String {
        return when (code) {
            UsbPrinter.CODE_PAPER -> context.getString(R.string.error_paper)
            UsbPrinter.CODE_COVER -> context.getString(R.string.error_cover)
            UsbPrinter.CODE_JAM,
            UsbPrinter.CODE_JAM_ALT -> context.getString(R.string.error_jam)
            else -> context.getString(R.string.error_print)
        }
    }

    companion object {
        private const val TAG = "HpLj1000Print"
    }
}
