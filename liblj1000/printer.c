/*
 * SPDX-FileCopyrightText: The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

#include "lj1000.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void sleep_ms(lj1000_usb* usb, unsigned ms) {
    if (usb->ops.sleep_ms) {
        usb->ops.sleep_ms(usb->ops.ctx, ms);
    }
}

int lj1000_write_all(lj1000_usb* usb, const uint8_t* buf, size_t len) {
    size_t off = 0;
    while (off < len) {
        int chunk = (int)((len - off) > LJ1000_USB_CHUNK ? LJ1000_USB_CHUNK : (len - off));
        int n = usb->ops.bulk_out(usb->ops.ctx, buf + off, chunk, 10000);
        if (n != chunk) {
            return -1;
        }
        off += (size_t)n;
    }
    return 0;
}

int lj1000_drain_in(lj1000_usb* usb) {
    uint8_t tmp[256];
    int i;
    for (i = 0; i < 32; i++) {
        int n = usb->ops.bulk_in(usb->ops.ctx, tmp, (int)sizeof(tmp), 50);
        if (n <= 0) {
            break;
        }
    }
    return 0;
}

int lj1000_read_id(lj1000_usb* usb, char* buf, int buflen) {
    if (!usb->ops.get_device_id) {
        return -1;
    }
    return usb->ops.get_device_id(usb->ops.ctx, buf, buflen);
}

int lj1000_id_has_fwver(const char* id) {
    return id && strstr(id, "FWVER:") != NULL;
}

int lj1000_upload_firmware(lj1000_usb* usb, const uint8_t* fw, size_t fw_len) {
    char id[256];
    int tries;

    if (!fw || fw_len == 0) {
        return -1;
    }
    if (lj1000_write_all(usb, fw, fw_len) < 0) {
        return -1;
    }
    sleep_ms(usb, LJ1000_FW_WAIT_MS);
    if (usb->ops.reopen) {
        usb->ops.reopen(usb->ops.ctx);
    }
    for (tries = 0; tries < 20; tries++) {
        if (lj1000_read_id(usb, id, (int)sizeof(id)) >= 0 && lj1000_id_has_fwver(id)) {
            return 0;
        }
        sleep_ms(usb, 500);
        if (usb->ops.reopen) {
            usb->ops.reopen(usb->ops.ctx);
        }
    }
    return -1;
}

int lj1000_ensure_firmware(lj1000_usb* usb, const uint8_t* fw, size_t fw_len) {
    char id[256];
    if (lj1000_read_id(usb, id, (int)sizeof(id)) < 0) {
        if (!usb->ops.reopen || usb->ops.reopen(usb->ops.ctx) < 0 ||
            lj1000_read_id(usb, id, (int)sizeof(id)) < 0) {
            return -1;
        }
    }
    if (lj1000_id_has_fwver(id)) {
        return 0;
    }
    return lj1000_upload_firmware(usb, fw, fw_len);
}

static int read_pjl_reply(lj1000_usb* usb, char* buf, int buflen) {
    int got = 0;
    int spins = 0;
    while (got < buflen - 1 && spins < 50) {
        int n = usb->ops.bulk_in(usb->ops.ctx, (uint8_t*)buf + got, buflen - 1 - got, 1000);
        if (n > 0) {
            got += n;
            buf[got] = 0;
            if (memchr(buf, 0x0c, (size_t)got)) {
                return got;
            }
        } else {
            spins++;
        }
    }
    buf[got] = 0;
    return got > 0 ? got : -1;
}

int lj1000_query_status(lj1000_usb* usb, struct lj1000_status* st) {
    char q[128];
    char reply[512];
    int qlen;

    lj1000_drain_in(usb);
    qlen = lj1000_build_pjl_status_query(q, sizeof(q));
    if (qlen < 0) {
        return -1;
    }
    if (lj1000_write_all(usb, (const uint8_t*)q, (size_t)qlen) < 0) {
        return -1;
    }
    if (read_pjl_reply(usb, reply, (int)sizeof(reply)) < 0) {
        return -1;
    }
    return lj1000_parse_status(reply, st);
}

int lj1000_wait_ready(lj1000_usb* usb, unsigned timeout_ms, struct lj1000_status* st) {
    unsigned waited = 0;
    struct lj1000_status local;
    if (!st) {
        st = &local;
    }
    while (waited <= timeout_ms) {
        if (lj1000_query_status(usb, st) == 0) {
            if (st->code == LJ1000_CODE_READY) {
                return 0;
            }
            if (st->code != LJ1000_CODE_INIT && st->code != LJ1000_CODE_BUSY) {
                return -1;
            }
        }
        sleep_ms(usb, 500);
        waited += 500;
    }
    return -1;
}

static int reply_saw_job(const char* buf) {
    return buf && (strstr(buf, "JOB START") || strstr(buf, "JOB END") || strstr(buf, "USTATUS PAGE"));
}

static int wait_enddoc(lj1000_usb* usb, unsigned timeout_ms, int* saw_job) {
    char buf[2048];
    int got = 0;
    unsigned waited = 0;

    buf[0] = 0;
    if (saw_job) {
        *saw_job = 0;
    }
    while (waited < timeout_ms && got < (int)sizeof(buf) - 1) {
        int n = usb->ops.bulk_in(usb->ops.ctx, (uint8_t*)buf + got, (int)sizeof(buf) - 1 - got,
                                 1000);
        waited += 1000;
        if (n > 0) {
            got += n;
            buf[got] = 0;
            if (saw_job && reply_saw_job(buf)) {
                *saw_job = 1;
            }
            if (strstr(buf, "ENDDOCPORT")) {
                return 0;
            }
        }
    }
    if (saw_job && reply_saw_job(buf)) {
        *saw_job = 1;
    }
    return strstr(buf, "ENDDOCPORT") ? 0 : -1;
}

static int wait_job_finished(lj1000_usb* usb, unsigned timeout_ms, int saw_job,
                             struct lj1000_status* st) {
    unsigned waited = 0;
    struct lj1000_status local;
    if (!st) {
        st = &local;
    }
    while (waited <= timeout_ms) {
        if (lj1000_query_status(usb, st) == 0) {
            if (st->code == LJ1000_CODE_BUSY || st->code == LJ1000_CODE_INIT) {
                saw_job = 1;
            } else if (st->code == LJ1000_CODE_READY) {
                /* The first READY after ENDDOCPORT can arrive before the
                 * engine goes busy. Keep the session open until the job
                 * has actually run. */
                if (saw_job) {
                    return 0;
                }
            } else if (st->code == LJ1000_CODE_PAPER) {
                /* Last sheet can leave the tray after a successful page. */
                return saw_job ? 0 : -1;
            } else if (st->code > 0) {
                return -1;
            }
        }
        sleep_ms(usb, 500);
        waited += 500;
    }
    return -1;
}

int lj1000_print_pages(lj1000_usb* usb, const uint8_t* fw, size_t fw_len,
                       const struct lj1000_page* pages, int npages, struct lj1000_status* st) {
    char pjl[512];
    int n;
    int i;
    int copies;
    uint8_t* zjs = NULL;
    size_t zjs_len = 0;
    int rc = -1;
    struct lj1000_page* expanded = NULL;
    int nexp = 0;

    if (!pages || npages <= 0) {
        return -1;
    }
    for (i = 0; i < npages; i++) {
        copies = pages[i].copies > 0 ? pages[i].copies : 1;
        nexp += copies;
    }
    expanded = calloc((size_t)nexp, sizeof(*expanded));
    if (!expanded) {
        return -1;
    }
    nexp = 0;
    for (i = 0; i < npages; i++) {
        copies = pages[i].copies > 0 ? pages[i].copies : 1;
        while (copies--) {
            expanded[nexp] = pages[i];
            expanded[nexp].copies = 1;
            nexp++;
        }
    }

    if (st) {
        memset(st, 0, sizeof(*st));
    }
    if (lj1000_ensure_firmware(usb, fw, fw_len) < 0) {
        goto out;
    }
    if (lj1000_wait_ready(usb, 20000, st) < 0) {
        goto out;
    }
    lj1000_drain_in(usb);
    n = lj1000_build_pjl_preamble(pjl, sizeof(pjl));
    if (n < 0 || lj1000_write_all(usb, (const uint8_t*)pjl, (size_t)n) < 0) {
        goto out;
    }
    if (lj1000_build_zjs_job(expanded, nexp, &zjs, &zjs_len) < 0) {
        goto out;
    }
    if (lj1000_write_all(usb, zjs, zjs_len) < 0) {
        goto out;
    }
    n = lj1000_build_pjl_trailer(pjl, sizeof(pjl));
    if (n < 0 || lj1000_write_all(usb, (const uint8_t*)pjl, (size_t)n) < 0) {
        goto out;
    }
    {
        int saw_job = 0;
        if (wait_enddoc(usb, 30000, &saw_job) < 0) {
            goto out;
        }
        if (wait_job_finished(usb, 30000, saw_job, st) < 0) {
            goto out;
        }
    }
    rc = 0;
out:
    free(zjs);
    free(expanded);
    return rc;
}
