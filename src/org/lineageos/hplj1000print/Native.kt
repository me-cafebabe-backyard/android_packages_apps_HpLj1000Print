/*
 * SPDX-FileCopyrightText: The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

package org.lineageos.hplj1000print

object Native {
    init {
        System.loadLibrary("hplj1000jni")
    }

    const val PAPER_LETTER = 1
    const val PAPER_A4 = 9

    external fun paperRaster(paper: Int, dpi: Int): IntArray?

    external fun pjlPreamble(): ByteArray?

    external fun pjlTrailer(): ByteArray?

    external fun pjlStatusQuery(): ByteArray?

    external fun parseStatusCode(reply: String): Int

    external fun buildZjsJob(
        paper: Int,
        dpi: Int,
        grayPages: Array<ByteArray>,
        widths: IntArray,
        heights: IntArray,
    ): ByteArray?
}
