/*
 * SPDX-FileCopyrightText: The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

#include "lj1000.h"
#include "usb_libusb.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint8_t *read_file(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    uint8_t *buf;
    long n;
    if (!f) {
        return NULL;
    }
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return NULL;
    }
    n = ftell(f);
    if (n < 0) {
        fclose(f);
        return NULL;
    }
    rewind(f);
    buf = malloc((size_t)n);
    if (!buf || fread(buf, 1, (size_t)n, f) != (size_t)n) {
        free(buf);
        fclose(f);
        return NULL;
    }
    fclose(f);
    *len = (size_t)n;
    return buf;
}

static const char *firmware_path(int argc, char **argv)
{
    int i;
    for (i = 1; i < argc - 1; i++) {
        if (strcmp(argv[i], "--firmware") == 0) {
            return argv[i + 1];
        }
    }
    return "firmware/sihp1000.img";
}

static void usage(const char *argv0)
{
    fprintf(stderr,
            "usage: %s [--firmware path] status|firmware|print-test "
            "[--paper letter|a4] [--dpi 300|600]\n",
            argv0);
}

int main(int argc, char **argv)
{
    const char *cmd = NULL;
    const char *fw_path;
    int paper = LJ1000_PAPER_A4;
    int dpi = 600;
    int i;
    lj1000_usb usb;
    uint8_t *fw = NULL;
    size_t fw_len = 0;
    char id[256];
    struct lj1000_status st = {0};
    int rc = 1;

    fw_path = firmware_path(argc, argv);
    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--firmware") == 0) {
            i++;
            continue;
        }
        if (strcmp(argv[i], "--paper") == 0 && i + 1 < argc) {
            paper = strcmp(argv[++i], "letter") == 0 ? LJ1000_PAPER_LETTER
                                                     : LJ1000_PAPER_A4;
            continue;
        }
        if (strcmp(argv[i], "--dpi") == 0 && i + 1 < argc) {
            dpi = atoi(argv[++i]);
            continue;
        }
        if (argv[i][0] != '-') {
            cmd = argv[i];
        }
    }
    if (!cmd) {
        usage(argv[0]);
        return 1;
    }

    fw = read_file(fw_path, &fw_len);
    if (!fw) {
        fprintf(stderr, "cannot read firmware %s\n", fw_path);
        return 1;
    }
    if (lj1000_usb_libusb_open(&usb) < 0) {
        fprintf(stderr, "cannot open LaserJet 1000\n");
        free(fw);
        return 1;
    }

    if (lj1000_read_id(&usb, id, (int)sizeof(id)) >= 0) {
        printf("id: %s\n", id);
    } else {
        printf("id: unavailable\n");
    }

    if (strcmp(cmd, "firmware") == 0) {
        rc = lj1000_ensure_firmware(&usb, fw, fw_len);
        if (rc == 0 && lj1000_read_id(&usb, id, (int)sizeof(id)) >= 0) {
            printf("id: %s\n", id);
        }
    } else if (strcmp(cmd, "status") == 0) {
        rc = lj1000_ensure_firmware(&usb, fw, fw_len);
        if (rc == 0 && lj1000_query_status(&usb, &st) == 0) {
            printf("CODE=%d %s ONLINE=%s\n", st.code, lj1000_status_text(st.code),
                   st.online ? "TRUE" : "FALSE");
        } else {
            rc = 1;
        }
    } else if (strcmp(cmd, "print-test") == 0) {
        struct lj1000_page page;
        int w;
        int h;
        uint8_t *gray;
        if (lj1000_paper_raster(paper, dpi, &w, &h) < 0) {
            fprintf(stderr, "bad paper/dpi\n");
            goto out;
        }
        gray = malloc((size_t)w * (size_t)h);
        if (!gray) {
            goto out;
        }
        lj1000_make_test_page(gray, w, h);
        page.paper = paper;
        page.dpi = dpi;
        page.copies = 1;
        page.gray = gray;
        page.width = w;
        page.height = h;
        printf("print-test %dx%d paper=%d dpi=%d\n", w, h, paper, dpi);
        rc = lj1000_print_pages(&usb, fw, fw_len, &page, 1, &st);
        free(gray);
        if (rc == 0) {
            printf("CODE=%d %s\n", st.code, lj1000_status_text(st.code));
        } else {
            fprintf(stderr, "print failed");
            if (st.code) {
                fprintf(stderr, " CODE=%d %s", st.code,
                        lj1000_status_text(st.code));
            }
            fprintf(stderr, "\n");
        }
    } else {
        usage(argv[0]);
    }

out:
    lj1000_usb_libusb_close(&usb);
    free(fw);
    return rc == 0 ? 0 : 1;
}
