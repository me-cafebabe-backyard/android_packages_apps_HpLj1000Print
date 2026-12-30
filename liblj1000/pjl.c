/*
 * SPDX-FileCopyrightText: The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

#include "lj1000.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char kUel[] = "\x1b%-12345X";

int lj1000_build_pjl_preamble(char* buf, size_t buflen) {
    int n = snprintf(buf, buflen,
                     "%s@PJL\r\n"
                     "@PJL SET DENSITY=3\r\n"
                     "@PJL SET JAMRECOVERY=ON\r\n"
                     "@PJL SET TRANSFERMODE=NORMAL\r\n"
                     "@PJL USTATUS DEVICE=ON\r\n"
                     "@PJL USTATUS JOB=ON\r\n"
                     "@PJL USTATUS PAGE=ON\r\n"
                     "@PJL JOB\r\n"
                     "@PJL ENTER LANGUAGE=ZJS\r\n",
                     kUel);
    return (n < 0 || (size_t)n >= buflen) ? -1 : n;
}

int lj1000_build_pjl_trailer(char* buf, size_t buflen) {
    int n = snprintf(buf, buflen,
                     "%s@PJL\r\n"
                     "@PJL USTATUSOFF\r\n"
                     "@PJL ECHO ENDDOCPORT\r\n"
                     "@PJL ENTER LANGUAGE=ZJS\r\n"
                     "%s@PJL\r\n"
                     "@PJL EOJ\r\n"
                     "@PJL ENTER LANGUAGE=ZJS\r\n",
                     kUel, kUel);
    return (n < 0 || (size_t)n >= buflen) ? -1 : n;
}

int lj1000_build_pjl_status_query(char* buf, size_t buflen) {
    int n = snprintf(buf, buflen,
                     "%s@PJL\r\n"
                     "@PJL INFO STATUS\r\n"
                     "%s",
                     kUel, kUel);
    return (n < 0 || (size_t)n >= buflen) ? -1 : n;
}

int lj1000_parse_status(const char* reply, struct lj1000_status* st) {
    const char* p;

    if (!reply || !st) {
        return -1;
    }
    memset(st, 0, sizeof(*st));
    strncpy(st->raw, reply, sizeof(st->raw) - 1);
    p = strstr(reply, "CODE=");
    if (!p) {
        return -1;
    }
    st->code = atoi(p + 5);
    p = strstr(reply, "ONLINE=");
    st->online = (p && strncmp(p + 7, "TRUE", 4) == 0) ? 1 : 0;
    p = strstr(reply, "DISPLAY=");
    if (p) {
        const char* start = strchr(p, '"');
        const char* end;
        if (start) {
            start++;
            end = strchr(start, '"');
            if (end) {
                size_t n = (size_t)(end - start);
                if (n >= sizeof(st->display)) {
                    n = sizeof(st->display) - 1;
                }
                memcpy(st->display, start, n);
            }
        }
    }
    return 0;
}

const char* lj1000_status_text(int code) {
    switch (code) {
        case LJ1000_CODE_READY:
            return "Ready";
        case LJ1000_CODE_BUSY:
            return "Busy";
        case LJ1000_CODE_INIT:
            return "Initializing";
        case LJ1000_CODE_PAPER:
            return "Load paper";
        case LJ1000_CODE_COVER:
            return "Cover open";
        case LJ1000_CODE_JAM:
        case LJ1000_CODE_JAM_ALT:
        case 40110:
            return "Paper jam";
        case 40024:
            return "Paper path fault";
        case 40200:
        case 50003:
        case 50005:
        case 50007:
        case 50500:
            return "Printer error";
        default:
            return "Unknown printer status";
    }
}
