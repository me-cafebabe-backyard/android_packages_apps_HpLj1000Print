/*
 * SPDX-FileCopyrightText: The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

package org.lineageos.hplj1000print

import android.content.Context
import android.hardware.usb.UsbConstants
import android.hardware.usb.UsbDevice
import android.hardware.usb.UsbDeviceConnection
import android.hardware.usb.UsbEndpoint
import android.hardware.usb.UsbInterface
import android.hardware.usb.UsbManager
import android.os.SystemClock

class UsbPrinter(private val context: Context) {
    private val usbManager = context.getSystemService(UsbManager::class.java)

    fun findDevice(): UsbDevice? {
        return usbManager.deviceList.values.firstOrNull {
            it.vendorId == VID && it.productId == PID
        }
    }

    fun hasPermission(device: UsbDevice): Boolean = usbManager.hasPermission(device)

    fun openReady(): Session? {
        repeat(10) {
            val device = findDevice()
            if (device != null && hasPermission(device)) {
                val session = open(device)
                if (session != null && session.readId() != null) {
                    return session
                }
                session?.close()
            }
            SystemClock.sleep(300)
        }
        return null
    }

    fun open(device: UsbDevice): Session? {
        if (!usbManager.hasPermission(device)) {
            return null
        }
        val connection = usbManager.openDevice(device) ?: return null
        val intf =
            findPrinterInterface(device)
                ?: run {
                    connection.close()
                    return null
                }
        if (!connection.claimInterface(intf, true)) {
            connection.close()
            return null
        }
        val outEp =
            findEndpoint(intf, UsbConstants.USB_DIR_OUT)
                ?: run {
                    connection.releaseInterface(intf)
                    connection.close()
                    return null
                }
        val inEp =
            findEndpoint(intf, UsbConstants.USB_DIR_IN)
                ?: run {
                    connection.releaseInterface(intf)
                    connection.close()
                    return null
                }
        return Session(connection, intf, outEp, inEp)
    }

    inner class Session(
        private val connection: UsbDeviceConnection,
        private val intf: UsbInterface,
        private val outEp: UsbEndpoint,
        private val inEp: UsbEndpoint,
    ) : AutoCloseable {
        fun readId(): String? {
            repeat(8) {
                val buf = ByteArray(1024)
                val n = connection.controlTransfer(0xa1, 0, 0, 0, buf, buf.size, 2000)
                if (n >= 2) {
                    val idLen = ((buf[0].toInt() and 0xff) shl 8) or (buf[1].toInt() and 0xff)
                    val copy = (idLen - 2).coerceAtMost(n - 2).coerceAtLeast(0)
                    return String(buf, 2, copy, Charsets.US_ASCII)
                }
                SystemClock.sleep(250)
            }
            return null
        }

        fun writeAll(data: ByteArray) {
            var off = 0
            while (off < data.size) {
                val chunk = minOf(CHUNK, data.size - off)
                val n = connection.bulkTransfer(outEp, data, off, chunk, 10000)
                if (n != chunk) {
                    throw IllegalStateException("USB write failed")
                }
                off += n
            }
        }

        fun readIn(timeoutMs: Int): ByteArray? {
            val deadline = SystemClock.elapsedRealtime() + timeoutMs
            val buf = ByteArray(512)
            while (SystemClock.elapsedRealtime() < deadline) {
                val remain = (deadline - SystemClock.elapsedRealtime()).toInt().coerceAtLeast(1)
                val n = connection.bulkTransfer(inEp, buf, buf.size, remain)
                if (n > 0) {
                    return buf.copyOf(n)
                }
            }
            return null
        }

        fun drain(): String {
            val acc = StringBuilder()
            repeat(32) {
                val chunk = readIn(50) ?: return acc.toString()
                acc.append(String(chunk, Charsets.ISO_8859_1))
            }
            return acc.toString()
        }

        fun readPjlReply(timeoutMs: Int): String {
            val out = StringBuilder()
            val deadline = SystemClock.elapsedRealtime() + timeoutMs
            while (SystemClock.elapsedRealtime() < deadline) {
                val chunk = readIn(1000) ?: continue
                out.append(String(chunk, Charsets.ISO_8859_1))
                if (out.contains('\u000c')) {
                    return out.toString()
                }
            }
            return out.toString()
        }

        fun queryStatus(): Int {
            return queryStatusKeepingUstatus().first
        }

        fun queryStatusKeepingUstatus(): Pair<Int, String> {
            val pending = drain()
            val query = Native.pjlStatusQuery() ?: return Pair(-1, pending)
            writeAll(query)
            val reply = pending + readPjlReply(5000)
            return Pair(Native.parseStatusCode(reply), reply)
        }

        fun waitReady(timeoutMs: Int): Int {
            val deadline = SystemClock.elapsedRealtime() + timeoutMs
            var last = -1
            while (SystemClock.elapsedRealtime() < deadline) {
                last = queryStatus()
                if (last == CODE_READY) {
                    return last
                }
                if (last != CODE_INIT && last != CODE_BUSY && last > 0) {
                    return last
                }
                SystemClock.sleep(500)
            }
            return last
        }

        fun waitJobFinished(timeoutMs: Int, sawJobStart: Boolean): Int {
            val deadline = SystemClock.elapsedRealtime() + timeoutMs
            var last = -1
            var sawJob = sawJobStart
            while (SystemClock.elapsedRealtime() < deadline) {
                val status = queryStatusKeepingUstatus()
                last = status.first
                if (replySawJob(status.second)) {
                    sawJob = true
                }
                if (last == CODE_BUSY || last == CODE_INIT) {
                    sawJob = true
                } else if (last == CODE_READY) {
                    if (sawJob) {
                        return last
                    }
                } else if (last == CODE_PAPER) {
                    return if (sawJob) CODE_READY else last
                } else if (last > 0) {
                    return last
                }
                SystemClock.sleep(500)
            }
            if (sawJob && (last == CODE_READY || last == CODE_PAPER)) {
                return CODE_READY
            }
            return -1
        }

        private fun replySawJob(reply: String): Boolean {
            return reply.contains("JOB START") ||
                reply.contains("JOB END") ||
                reply.contains("USTATUS PAGE")
        }

        fun ensureFirmware(): Boolean {
            val id = readId() ?: throw IllegalStateException("GET_DEVICE_ID failed")
            if (id.contains("FWVER:")) {
                return false
            }
            val fw = context.assets.open("sihp1000.img").use { it.readBytes() }
            writeAll(fw)
            SystemClock.sleep(4000)
            return true
        }

        fun waitFirmwareResident() {
            repeat(20) {
                val now = readId()
                if (now != null && now.contains("FWVER:")) {
                    return
                }
                SystemClock.sleep(500)
            }
            throw IllegalStateException("firmware did not become resident")
        }

        fun waitEndDoc(timeoutMs: Int): String {
            val deadline = SystemClock.elapsedRealtime() + timeoutMs
            val acc = StringBuilder()
            while (SystemClock.elapsedRealtime() < deadline) {
                val chunk = readIn(1000) ?: continue
                acc.append(String(chunk, Charsets.ISO_8859_1))
                if (acc.contains("ENDDOCPORT")) {
                    return acc.toString()
                }
            }
            return acc.toString()
        }

        override fun close() {
            connection.releaseInterface(intf)
            connection.close()
        }
    }

    companion object {
        const val VID = 0x03f0
        const val PID = 0x0517
        const val CHUNK = 4096
        const val CODE_READY = 10001
        const val CODE_BUSY = 10002
        const val CODE_INIT = 10003
        const val CODE_PAPER = 11000
        const val CODE_COVER = 40021
        const val CODE_JAM = 40022
        const val CODE_JAM_ALT = 40023

        private fun findPrinterInterface(device: UsbDevice): UsbInterface? {
            for (i in 0 until device.interfaceCount) {
                val intf = device.getInterface(i)
                if (intf.interfaceClass == UsbConstants.USB_CLASS_PRINTER) {
                    return intf
                }
            }
            return if (device.interfaceCount > 0) device.getInterface(0) else null
        }

        private fun findEndpoint(intf: UsbInterface, dir: Int): UsbEndpoint? {
            for (i in 0 until intf.endpointCount) {
                val ep = intf.getEndpoint(i)
                if (ep.type == UsbConstants.USB_ENDPOINT_XFER_BULK && ep.direction == dir) {
                    return ep
                }
            }
            return null
        }
    }
}
