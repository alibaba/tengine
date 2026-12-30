/*
 * Copyright (C) 2026 Alibaba Group Holding Limited
 */


/*
 * JSON row sizing and serialization for the reqstat module. This header only
 * depends on a few ngx primitives, so the same source is compiled into the
 * module and into the stand-alone unit tests in tests/.
 *
 * Zone keys are built from request variables and are cut at key_len bytes, so
 * they are untrusted and may contain any byte sequence.
 */


#ifndef _NGX_HTTP_REQSTAT_JSON_H_INCLUDED_
#define _NGX_HTTP_REQSTAT_JSON_H_INCLUDED_


/* a control byte is the worst case: one byte becomes "\u00XX" */
#define NGX_HTTP_REQSTAT_JSON_ESCAPE    6


typedef struct {
    ngx_str_t                    label;     /* rendered as ,"name": */
    off_t                        offset;    /* of the counter in a node */
} ngx_http_reqstat_json_field_t;


/* the length of the valid UTF-8 sequence at p (RFC 3629), or 0 */

static size_t
ngx_http_reqstat_json_utf8(u_char *p, u_char *last)
{
    u_char  min, max;
    size_t  i, len;

    min = 0x80;
    max = 0xbf;

    if (*p < 0x80) {
        return 1;

    } else if (*p >= 0xc2 && *p <= 0xdf) {
        len = 2;

    } else if (*p >= 0xe0 && *p <= 0xef) {
        len = 3;

        if (*p == 0xe0) {
            min = 0xa0;                     /* overlong */

        } else if (*p == 0xed) {
            max = 0x9f;                     /* surrogates */
        }

    } else if (*p >= 0xf0 && *p <= 0xf4) {
        len = 4;

        if (*p == 0xf0) {
            min = 0x90;                     /* overlong */

        } else if (*p == 0xf4) {
            max = 0x8f;                     /* above U+10FFFF */
        }

    } else {
        return 0;
    }

    if ((size_t) (last - p) < len || p[1] < min || p[1] > max) {
        return 0;
    }

    for (i = 2; i < len; i++) {
        if (p[i] < 0x80 || p[i] > 0xbf) {
            return 0;
        }
    }

    return len;
}


/*
 * Writes src as the contents of a JSON string. Every byte that is not part of
 * a valid UTF-8 sequence is replaced with U+FFFD. The result takes at most
 * NGX_HTTP_REQSTAT_JSON_ESCAPE * len bytes.
 */

static u_char *
ngx_http_reqstat_json_escape(u_char *dst, u_char *src, size_t len)
{
    u_char   ch;
    size_t   n;
    u_char  *last;

    if (len == 0) {
        return dst;
    }

    last = src + len;

    while (src < last) {
        ch = *src;

        if (ch > 0x1f && ch < 0x80 && ch != '"' && ch != '\\') {
            *dst++ = ch;
            src++;
            continue;
        }

        n = ngx_http_reqstat_json_utf8(src, last);

        if (n == 0) {
            *dst++ = 0xef;
            *dst++ = 0xbf;
            *dst++ = 0xbd;
            src++;

        } else if (n == 1) {
            dst = (u_char *) ngx_escape_json(dst, src, 1);
            src++;

        } else {
            dst = ngx_cpymem(dst, src, n);
            src += n;
        }
    }

    return dst;
}


/* the room needed for an escaped string of len bytes and a fixed part */

static ngx_int_t
ngx_http_reqstat_json_size(size_t len, size_t fixed, size_t *size)
{
    if (fixed > NGX_MAX_SIZE_T_VALUE
        || len > (NGX_MAX_SIZE_T_VALUE - fixed) / NGX_HTTP_REQSTAT_JSON_ESCAPE)
    {
        return NGX_ERROR;
    }

    *size = fixed + NGX_HTTP_REQSTAT_JSON_ESCAPE * len;

    return NGX_OK;
}


/* the fixed part of a row, the leading comma included */

static ngx_int_t
ngx_http_reqstat_json_row_fixed(ngx_http_reqstat_json_field_t *field,
    ngx_uint_t nfields, size_t *fixed)
{
    size_t      size, max;
    ngx_uint_t  i;

    size = sizeof(",{\"kv\":\"\"}") - 1;

    for (i = 0; i < nfields; i++) {
        if (size > NGX_MAX_SIZE_T_VALUE - NGX_ATOMIC_T_LEN) {
            return NGX_ERROR;
        }

        max = NGX_MAX_SIZE_T_VALUE - NGX_ATOMIC_T_LEN - size;

        if (field[i].label.len > max) {
            return NGX_ERROR;
        }

        size += field[i].label.len + NGX_ATOMIC_T_LEN;
    }

    *fixed = size;

    return NGX_OK;
}


static u_char *
ngx_http_reqstat_json_number(u_char *p, ngx_atomic_uint_t n)
{
    u_char  *d, digits[NGX_ATOMIC_T_LEN];

    d = digits + NGX_ATOMIC_T_LEN;

    do {
        *--d = (u_char) (n % 10 + '0');
        n /= 10;
    } while (n);

    return ngx_cpymem(p, d, (size_t) (digits + NGX_ATOMIC_T_LEN - d));
}


static u_char *
ngx_http_reqstat_json_row(u_char *p, ngx_uint_t first, u_char *key, size_t len,
    ngx_atomic_uint_t *value, ngx_http_reqstat_json_field_t *field,
    ngx_uint_t nfields)
{
    ngx_uint_t  i;

    if (!first) {
        *p++ = ',';
    }

    p = ngx_cpymem(p, "{\"kv\":\"", sizeof("{\"kv\":\"") - 1);
    p = ngx_http_reqstat_json_escape(p, key, len);
    *p++ = '"';

    for (i = 0; i < nfields; i++) {
        p = ngx_cpymem(p, field[i].label.data, field[i].label.len);
        p = ngx_http_reqstat_json_number(p, value[i]);
    }

    *p++ = '}';

    return p;
}


#endif /* _NGX_HTTP_REQSTAT_JSON_H_INCLUDED_ */
