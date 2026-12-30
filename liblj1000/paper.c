/*
 * SPDX-FileCopyrightText: The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

#include "lj1000.h"

int lj1000_muldiv(int n, int a, int b) {
    if (b == 0) {
        return 0;
    }
    return (n * a + b / 2) / b;
}

int lj1000_jbig_stride(int width) {
    return (width + 7) / 8;
}

int lj1000_paper_raster(int paper, int dpi, int* width, int* height) {
    int paper_w;
    int paper_h;
    int unit;
    int margin_units;
    int margin;
    int printable_w;
    int printable_h;
    int divisor;
    int w;
    int h;

    if (dpi != 300 && dpi != 600) {
        return -1;
    }

    switch (paper) {
        case LJ1000_PAPER_LETTER:
            paper_w = 850;
            paper_h = 1100;
            unit = 4;
            margin_units = 300;
            break;
        case LJ1000_PAPER_A4:
            paper_w = 2100;
            paper_h = 2970;
            unit = 2;
            margin_units = 118;
            break;
        default:
            return -1;
    }

    margin = lj1000_muldiv(50, 100, margin_units);
    printable_w = paper_w - 2 * margin;
    printable_h = paper_h - 2 * margin;
    divisor = (unit == 4) ? 100 : 254;
    w = lj1000_muldiv(printable_w, dpi, divisor);
    h = lj1000_muldiv(printable_h, dpi, divisor);
    w = (w / 32) * 32;
    h = (h / 32) * 32;
    if (width) {
        *width = w;
    }
    if (height) {
        *height = h;
    }
    return 0;
}
