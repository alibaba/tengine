/*
 * Copyright (C) 2026 Alibaba Group Holding Limited
 */

/*
 * Stand-alone unit tests for the reqstat JSON serialization
 * (ngx_http_reqstat_json.h).
 *
 * The header depends only on a few ngx primitives; they are stubbed here, so
 * the source that ships in the module is tested without an nginx build:
 *
 *     cc -Wall -Wextra -o test_reqstat_json test_reqstat_json.c
 *     ./test_reqstat_json
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stddef.h>
#include <sys/types.h>

/* --- minimal ngx compatibility layer --------------------------------- */

typedef unsigned char       u_char;
typedef intptr_t            ngx_int_t;
typedef uintptr_t           ngx_uint_t;
typedef uintptr_t           ngx_atomic_uint_t;
typedef volatile uintptr_t  ngx_atomic_t;

typedef struct {
    size_t   len;
    u_char  *data;
} ngx_str_t;

#define NGX_OK       0
#define NGX_ERROR   -1

/* half of SIZE_MAX, as in auto/types/sizeof */
#define NGX_MAX_SIZE_T_VALUE  (SIZE_MAX >> 1)

#if (UINTPTR_MAX > 0xffffffff)
#define NGX_ATOMIC_T_LEN  (sizeof("-9223372036854775808") - 1)
#else
#define NGX_ATOMIC_T_LEN  (sizeof("-2147483648") - 1)
#endif

#define ngx_cpymem(dst, src, n)  (((u_char *) memcpy(dst, src, n)) + (n))

/* a copy of ngx_escape_json() from src/core/ngx_string.c */

static uintptr_t
ngx_escape_json(u_char *dst, u_char *src, size_t size)
{
    u_char      ch;
    ngx_uint_t  len;

    if (dst == NULL) {
        len = 0;

        while (size) {
            ch = *src++;

            if (ch == '\\' || ch == '"') {
                len++;

            } else if (ch <= 0x1f) {

                switch (ch) {
                case '\n':
                case '\r':
                case '\t':
                case '\b':
                case '\f':
                    len++;
                    break;

                default:
                    len += sizeof("\\u001F") - 2;
                }
            }

            size--;
        }

        return (uintptr_t) len;
    }

    while (size) {
        ch = *src++;

        if (ch > 0x1f) {

            if (ch == '\\' || ch == '"') {
                *dst++ = '\\';
            }

            *dst++ = ch;

        } else {
            *dst++ = '\\';

            switch (ch) {
            case '\n':
                *dst++ = 'n';
                break;

            case '\r':
                *dst++ = 'r';
                break;

            case '\t':
                *dst++ = 't';
                break;

            case '\b':
                *dst++ = 'b';
                break;

            case '\f':
                *dst++ = 'f';
                break;

            default:
                *dst++ = 'u'; *dst++ = '0'; *dst++ = '0';
                *dst++ = '0' + (ch >> 4);

                ch &= 0xf;

                *dst++ = (ch < 10) ? ('0' + ch) : ('A' + ch - 10);
            }
        }

        size--;
    }

    return (uintptr_t) dst;
}

#include "../ngx_http_reqstat_json.h"

/* --- tiny test framework --------------------------------------------- */

static int tests_run = 0;
static int tests_failed = 0;

#define CHECK(cond, msg)                                                      \
    do {                                                                      \
        tests_run++;                                                          \
        if (!(cond)) {                                                        \
            tests_failed++;                                                   \
            printf("FAIL: %s (%s:%d)\n", (msg), __FILE__, __LINE__);          \
        }                                                                     \
    } while (0)

/*
 * The source and the destination are heap blocks of the exact size, so that a
 * read or a write past them is reported by AddressSanitizer.
 */

static int
escapes_to(const char *src, size_t len, const char *want)
{
    int      rc;
    size_t   n, size;
    u_char  *in, *out, *last;

    if (ngx_http_reqstat_json_size(len, 0, &size) != NGX_OK) {
        return 0;
    }

    in = malloc(len ? len : 1);
    out = malloc(size ? size : 1);
    if (in == NULL || out == NULL) {
        abort();
    }

    memcpy(in, src, len);

    last = ngx_http_reqstat_json_escape(out, in, len);
    n = last - out;

    rc = (n == strlen(want) && memcmp(out, want, n) == 0);

    free(in);
    free(out);

    return rc;
}

#define ESCAPES(src, want)                                                    \
    CHECK(escapes_to(src, sizeof(src) - 1, want), #src)

#define BAD  "\xef\xbf\xbd"

static void
test_control_bytes(void)
{
    int   c;
    char  src[1], want[8];

    for (c = 0; c <= 0x1f; c++) {
        src[0] = (char) c;

        switch (c) {
        case '\n': strcpy(want, "\\n"); break;
        case '\r': strcpy(want, "\\r"); break;
        case '\t': strcpy(want, "\\t"); break;
        case '\b': strcpy(want, "\\b"); break;
        case '\f': strcpy(want, "\\f"); break;
        default:   snprintf(want, sizeof(want), "\\u%04X", c);
        }

        CHECK(escapes_to(src, 1, want), want);
    }

    ESCAPES("", "");
    CHECK(ngx_http_reqstat_json_escape(NULL, NULL, 0) == NULL, "no key");
    ESCAPES("a,b/c", "a,b/c");
    ESCAPES("\"\\", "\\\"\\\\");
    ESCAPES("\x7f", "\x7f");
}

static void
test_utf8(void)
{
    /* valid, the first and the last of each length */
    ESCAPES("\xc2\x80\xdf\xbf", "\xc2\x80\xdf\xbf");
    ESCAPES("\xe0\xa0\x80\xef\xbf\xbf", "\xe0\xa0\x80\xef\xbf\xbf");
    ESCAPES("\xed\x9f\xbf\xee\x80\x80", "\xed\x9f\xbf\xee\x80\x80");
    ESCAPES("\xf0\x90\x80\x80\xf4\x8f\xbf\xbf",
            "\xf0\x90\x80\x80\xf4\x8f\xbf\xbf");

    /* bytes that never start a sequence */
    ESCAPES("a\xff" "b", "a" BAD "b");
    ESCAPES("\x80", BAD);
    ESCAPES("\xc0\xaf", BAD BAD);
    ESCAPES("\xc1\xbf", BAD BAD);
    ESCAPES("\xf5\x80", BAD BAD);

    /* overlong, surrogate and above U+10FFFF */
    ESCAPES("\xe0\x9f\xbf", BAD BAD BAD);
    ESCAPES("\xf0\x8f\xbf\xbf", BAD BAD BAD BAD);
    ESCAPES("\xed\xa0\x80", BAD BAD BAD);
    ESCAPES("\xf4\x90\x80\x80", BAD BAD BAD BAD);

    /* cut at the end of a key */
    ESCAPES("a\xc3", "a" BAD);
    ESCAPES("a\xe4\xb8", "a" BAD BAD);
    ESCAPES("a\xf0\x9f\x98", "a" BAD BAD BAD);

    /* the byte after a broken sequence is kept and still escaped */
    ESCAPES("\xc3\"", BAD "\\\"");
    ESCAPES("\xe4\xb8\n", BAD BAD "\\n");
    ESCAPES("\xf0\x9f\x98" "a", BAD BAD BAD "a");
}

static void
test_size(void)
{
    size_t  size, max;

    CHECK(ngx_http_reqstat_json_size(0, 10, &size) == NGX_OK && size == 10,
          "empty key");
    CHECK(ngx_http_reqstat_json_size(152, 10, &size) == NGX_OK
          && size == 922, "default key length");

    max = (NGX_MAX_SIZE_T_VALUE - 10) / 6;

    CHECK(ngx_http_reqstat_json_size(max, 10, &size) == NGX_OK
          && size == 10 + 6 * max, "largest length");
    CHECK(ngx_http_reqstat_json_size(max + 1, 10, &size) == NGX_ERROR,
          "overflow by one");
    CHECK(ngx_http_reqstat_json_size(NGX_MAX_SIZE_T_VALUE, 0, &size)
          == NGX_ERROR, "overflow");
    CHECK(ngx_http_reqstat_json_size(1, NGX_MAX_SIZE_T_VALUE, &size)
          == NGX_ERROR, "overflow of the fixed part");
    CHECK(ngx_http_reqstat_json_size(0, NGX_MAX_SIZE_T_VALUE, &size)
          == NGX_OK && size == NGX_MAX_SIZE_T_VALUE, "largest fixed part");
    CHECK(ngx_http_reqstat_json_size(1, (size_t) NGX_MAX_SIZE_T_VALUE + 1,
                                     &size)
          == NGX_ERROR, "fixed part above the maximum by one");
    CHECK(ngx_http_reqstat_json_size(1, SIZE_MAX, &size) == NGX_ERROR,
          "fixed part far above the maximum");
}

static void
test_row_fixed(void)
{
    size_t                         base, size, max;
    ngx_http_reqstat_json_field_t  field[2];

    memset(field, 0, sizeof(field));

    CHECK(ngx_http_reqstat_json_row_fixed(field, 0, &base) == NGX_OK
          && base == sizeof(",{\"kv\":\"\"}") - 1, "no fields");

    max = NGX_MAX_SIZE_T_VALUE - NGX_ATOMIC_T_LEN - base;

    field[0].label.len = max;
    CHECK(ngx_http_reqstat_json_row_fixed(field, 1, &size) == NGX_OK
          && size == NGX_MAX_SIZE_T_VALUE, "largest label");
    CHECK(ngx_http_reqstat_json_row_fixed(field, 2, &size) == NGX_ERROR,
          "no room for one more counter");

    field[0].label.len = max + 1;
    CHECK(ngx_http_reqstat_json_row_fixed(field, 1, &size) == NGX_ERROR,
          "label overflow by one");

    field[0].label.len = SIZE_MAX;
    CHECK(ngx_http_reqstat_json_row_fixed(field, 1, &size) == NGX_ERROR,
          "label overflow");
}

static void
test_number(void)
{
    size_t             i;
    char               want[32];
    u_char             out[NGX_ATOMIC_T_LEN], *last;
    ngx_atomic_uint_t  n[] = { 0, 9, 10, 4294967295u, UINTPTR_MAX };

    for (i = 0; i < sizeof(n) / sizeof(n[0]); i++) {
        snprintf(want, sizeof(want), "%ju", (uintmax_t) n[i]);
        last = ngx_http_reqstat_json_number(out, n[i]);

        CHECK((size_t) (last - out) == strlen(want)
              && memcmp(out, want, last - out) == 0, want);
    }
}

#define LABEL(s)  { sizeof(s) - 1, (u_char *) s }

static ngx_http_reqstat_json_field_t  fields[] = {
    { LABEL(",\"a\":"), 0 },
    { LABEL(",\"$b\":"), 0 }
};

static void
check_row(ngx_atomic_uint_t *value, ngx_uint_t first, const char *key, size_t len,
    ngx_uint_t nfields, const char *want, int exact)
{
    size_t   n, size, fixed;
    u_char  *out, *last;

    if (ngx_http_reqstat_json_row_fixed(fields, nfields, &fixed) != NGX_OK
        || ngx_http_reqstat_json_size(len, fixed, &size) != NGX_OK)
    {
        CHECK(0, "row size");
        return;
    }

    out = malloc(size);
    if (out == NULL) {
        abort();
    }

    last = ngx_http_reqstat_json_row(out, first, (u_char *) key, len, value,
                                     fields, nfields);
    n = last - out;

    CHECK(n == strlen(want) && memcmp(out, want, n) == 0, want);
    CHECK(n <= size, "row fits");

    if (exact) {
        CHECK(n == size, "the bound is exact");
    }

    free(out);
}

static void
test_row(void)
{
    int      i;
    char     key[640], want[8192], *p, *end;

    ngx_atomic_uint_t  value[2] = { 0, 7 };

    check_row(value, 1, "", 0, 2, "{\"kv\":\"\",\"a\":0,\"$b\":7}", 0);
    check_row(value, 0, "k", 1, 1, ",{\"kv\":\"k\",\"a\":0}", 0);
    check_row(value, 0, "", 0, 0, ",{\"kv\":\"\"}", 1);

    /* the worst case: control bytes only and the largest counters */

    value[0] = UINTPTR_MAX;
    value[1] = UINTPTR_MAX;

    memset(key, 0x01, sizeof(key));

    end = want + sizeof(want);
    p = want + snprintf(want, sizeof(want), ",{\"kv\":\"");
    for (i = 0; i < (int) sizeof(key); i++) {
        p += snprintf(p, end - p, "\\u0001");
    }
    snprintf(p, end - p, "\",\"a\":%ju,\"$b\":%ju}", (uintmax_t) UINTPTR_MAX,
            (uintmax_t) UINTPTR_MAX);

    check_row(value, 0, key, sizeof(key), 2, want,
              NGX_ATOMIC_T_LEN == 20);

    value[0] = UINT32_MAX;
    value[1] = 1;

    check_row(value, 1, "k", 1, 2,
              "{\"kv\":\"k\",\"a\":4294967295,\"$b\":1}", 0);
}

int
main(void)
{
    test_control_bytes();
    test_utf8();
    test_size();
    test_row_fixed();
    test_number();
    test_row();

    printf("%d checks, %d failed\n", tests_run, tests_failed);

    return tests_failed ? 1 : 0;
}
