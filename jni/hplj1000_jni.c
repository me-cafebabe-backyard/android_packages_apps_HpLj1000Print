/*
 * SPDX-FileCopyrightText: The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

#include "lj1000.h"

#include <jni.h>
#include <stdlib.h>
#include <string.h>

JNIEXPORT jintArray JNICALL Java_org_lineageos_hplj1000print_Native_paperRaster(JNIEnv* env,
                                                                                jclass clazz,
                                                                                jint paper,
                                                                                jint dpi) {
    int width = 0;
    int height = 0;
    jintArray out;
    jint vals[2];

    (void)clazz;
    if (lj1000_paper_raster(paper, dpi, &width, &height) < 0) {
        return NULL;
    }
    vals[0] = width;
    vals[1] = height;
    out = (*env)->NewIntArray(env, 2);
    if (!out) {
        return NULL;
    }
    (*env)->SetIntArrayRegion(env, out, 0, 2, vals);
    return out;
}

JNIEXPORT jbyteArray JNICALL Java_org_lineageos_hplj1000print_Native_pjlPreamble(JNIEnv* env,
                                                                                 jclass clazz) {
    char buf[512];
    int n;
    jbyteArray out;

    (void)clazz;
    n = lj1000_build_pjl_preamble(buf, sizeof(buf));
    if (n < 0) {
        return NULL;
    }
    out = (*env)->NewByteArray(env, n);
    (*env)->SetByteArrayRegion(env, out, 0, n, (jbyte*)buf);
    return out;
}

JNIEXPORT jbyteArray JNICALL Java_org_lineageos_hplj1000print_Native_pjlTrailer(JNIEnv* env,
                                                                                jclass clazz) {
    char buf[512];
    int n;
    jbyteArray out;

    (void)clazz;
    n = lj1000_build_pjl_trailer(buf, sizeof(buf));
    if (n < 0) {
        return NULL;
    }
    out = (*env)->NewByteArray(env, n);
    (*env)->SetByteArrayRegion(env, out, 0, n, (jbyte*)buf);
    return out;
}

JNIEXPORT jbyteArray JNICALL Java_org_lineageos_hplj1000print_Native_pjlStatusQuery(JNIEnv* env,
                                                                                    jclass clazz) {
    char buf[128];
    int n;
    jbyteArray out;

    (void)clazz;
    n = lj1000_build_pjl_status_query(buf, sizeof(buf));
    if (n < 0) {
        return NULL;
    }
    out = (*env)->NewByteArray(env, n);
    (*env)->SetByteArrayRegion(env, out, 0, n, (jbyte*)buf);
    return out;
}

JNIEXPORT jint JNICALL Java_org_lineageos_hplj1000print_Native_parseStatusCode(JNIEnv* env,
                                                                               jclass clazz,
                                                                               jstring reply) {
    const char* utf;
    struct lj1000_status st;

    (void)clazz;
    if (!reply) {
        return -1;
    }
    utf = (*env)->GetStringUTFChars(env, reply, NULL);
    if (!utf) {
        return -1;
    }
    if (lj1000_parse_status(utf, &st) < 0) {
        (*env)->ReleaseStringUTFChars(env, reply, utf);
        return -1;
    }
    (*env)->ReleaseStringUTFChars(env, reply, utf);
    return st.code;
}

JNIEXPORT jbyteArray JNICALL Java_org_lineageos_hplj1000print_Native_buildZjsJob(
        JNIEnv* env, jclass clazz, jint paper, jint dpi, jobjectArray grayPages, jintArray widths,
        jintArray heights) {
    jsize npages;
    struct lj1000_page* pages;
    jint* w;
    jint* h;
    uint8_t* zjs = NULL;
    size_t zjs_len = 0;
    jbyteArray out = NULL;
    int i;

    (void)clazz;
    if (!grayPages || !widths || !heights) {
        return NULL;
    }
    npages = (*env)->GetArrayLength(env, grayPages);
    if (npages <= 0) {
        return NULL;
    }
    pages = calloc((size_t)npages, sizeof(*pages));
    w = (*env)->GetIntArrayElements(env, widths, NULL);
    h = (*env)->GetIntArrayElements(env, heights, NULL);
    if (!pages || !w || !h) {
        goto out;
    }
    for (i = 0; i < npages; i++) {
        jbyteArray arr = (jbyteArray)(*env)->GetObjectArrayElement(env, grayPages, i);
        jsize len;
        jbyte* bytes;
        if (!arr) {
            goto out;
        }
        len = (*env)->GetArrayLength(env, arr);
        if (len < w[i] * h[i]) {
            (*env)->DeleteLocalRef(env, arr);
            goto out;
        }
        bytes = (*env)->GetByteArrayElements(env, arr, NULL);
        pages[i].paper = paper;
        pages[i].dpi = dpi;
        pages[i].copies = 1;
        pages[i].width = w[i];
        pages[i].height = h[i];
        pages[i].gray = (const uint8_t*)bytes;
        (*env)->DeleteLocalRef(env, arr);
        if (!bytes) {
            goto out;
        }
    }
    if (lj1000_build_zjs_job(pages, npages, &zjs, &zjs_len) == 0) {
        out = (*env)->NewByteArray(env, (jsize)zjs_len);
        if (out) {
            (*env)->SetByteArrayRegion(env, out, 0, (jsize)zjs_len, (jbyte*)zjs);
        }
    }
out:
    for (i = 0; i < npages; i++) {
        jbyteArray arr;
        if (!pages || !pages[i].gray) {
            continue;
        }
        arr = (jbyteArray)(*env)->GetObjectArrayElement(env, grayPages, i);
        if (arr) {
            (*env)->ReleaseByteArrayElements(env, arr, (jbyte*)pages[i].gray, JNI_ABORT);
            (*env)->DeleteLocalRef(env, arr);
        }
    }
    if (w) {
        (*env)->ReleaseIntArrayElements(env, widths, w, JNI_ABORT);
    }
    if (h) {
        (*env)->ReleaseIntArrayElements(env, heights, h, JNI_ABORT);
    }
    free(pages);
    free(zjs);
    return out;
}
