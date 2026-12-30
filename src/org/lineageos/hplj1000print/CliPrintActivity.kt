/*
 * SPDX-FileCopyrightText: The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

package org.lineageos.hplj1000print

import android.app.Activity
import android.os.Bundle
import android.os.ParcelFileDescriptor
import android.util.Log
import java.io.File
import java.util.concurrent.Executors

class CliPrintActivity : Activity() {
    private val executor = Executors.newSingleThreadExecutor()

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        val path = intent.getStringExtra(EXTRA_PATH)
        val paperName = intent.getStringExtra(EXTRA_PAPER) ?: "a4"
        val dpi = intent.getIntExtra(EXTRA_DPI, 600)
        val copies = intent.getIntExtra(EXTRA_COPIES, 1)
        val dumpRaster = intent.getBooleanExtra(EXTRA_DUMP, false)
        val landscape = intent.getBooleanExtra(EXTRA_LANDSCAPE, false)
        if (path.isNullOrEmpty()) {
            writeResult("missing path")
            finish()
            return
        }
        executor.execute {
            val result =
                try {
                    val paper = if (paperName == "letter") Native.PAPER_LETTER else Native.PAPER_A4
                    ParcelFileDescriptor.open(File(path), ParcelFileDescriptor.MODE_READ_ONLY)
                        .use { pfd ->
                            PrintEngine(this)
                                .printPdf(pfd, paper, dpi, copies, dumpRaster, landscape)
                        }
                    if (dumpRaster) "dumped" else "printed"
                } catch (e: Exception) {
                    Log.e(TAG, "cli print failed", e)
                    e.message ?: "print failed"
                }
            writeResult(result)
            runOnUiThread { finish() }
        }
    }

    override fun onDestroy() {
        executor.shutdown()
        super.onDestroy()
    }

    private fun writeResult(result: String) {
        Log.i(TAG, "cli result=$result")
        File(filesDir, RESULT_FILE).writeText(result + "\n")
    }

    companion object {
        private const val TAG = "HpLj1000Print"
        const val EXTRA_PATH = "path"
        const val EXTRA_PAPER = "paper"
        const val EXTRA_DPI = "dpi"
        const val EXTRA_COPIES = "copies"
        const val EXTRA_DUMP = "dump"
        const val EXTRA_LANDSCAPE = "landscape"
        const val RESULT_FILE = "cli-print-result.txt"
    }
}
