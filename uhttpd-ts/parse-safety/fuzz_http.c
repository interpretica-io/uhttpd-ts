/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright (C) 2026 Interpretica Unipessoal Lda */
/*
 * libFuzzer target over uhttpd's HTTP request-line parser.
 * client_parse_request takes the first line of an HTTP request (the
 * request line, with no trailing CRLF: the server strips it before the
 * call) and tokenizes it into the method, the URL and the version with
 * strtok, looks the method and version up in the method and version
 * tables, stores the URL, and classifies the request. libFuzzer mutates
 * the request-line bytes so the tokenization, the table lookups and the
 * string handling see malformed input.
 *
 * The whole input is treated as one request line. It is copied into a
 * private, writable, NUL-terminated buffer, because client_parse_request
 * calls strtok, which writes into its argument, and the real caller
 * (client_init_cb) passes a NUL-terminated line.
 *
 * This file is not a TE test. The parse-safety prologue compiles it with
 * -fsanitize=fuzzer,address against the pinned, patched client.c (which
 * this file #includes, since client_parse_request is static) into the fuzz
 * target that tapi_fuzz drives, with dead-code strip so only
 * client_parse_request is kept (decision D10). A libFuzzer binary also
 * replays one input file given as an argument, which the boundary driver
 * (parse_drive) uses.
 *
 * client_parse_request's one cross-unit reference is blobmsg_add_field
 * (blobmsg_add_string is static inline in <libubox/blobmsg.h> and inlines
 * to it); it is stubbed below, so no libubox object is built or linked.
 * The stub reads the value bytes so a bad pointer from the parser faults
 * under AddressSanitizer. The unit is compiled without -DHAVE_UBUS, so
 * uhttpd.h pulls in only the libubox headers.
 */

#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <libubox/blobmsg.h>
#include <libubox/blob.h>
#include <libubox/ustream.h>
#include <libubox/uloop.h>

#include "uhttpd.h"

/* The one real libubox symbol the kept parser references on the fuzzed
 * path. Stub it: read the value bytes so a bad pointer from the parser
 * faults under ASan. */
int
blobmsg_add_field(struct blob_buf *buf, int type, const char *name,
                  const void *data, unsigned int len)
{
    volatile const unsigned char *p = data;
    unsigned int i;
    int sum = 0;

    for (i = 0; i < len; i++)
        sum += p[i];
    (void)buf;
    (void)type;
    (void)name;
    return sum & 1;
}

/*
 * Link-only stubs for the daemon callees of the read-callback graph.
 *
 * client.c holds a static read-callback dispatch table
 * (read_cbs[] = { client_init_cb, client_header_cb, client_data_cb }).
 * Under -fsanitize=address, AddressSanitizer registers every instrumented
 * global, and on a toolchain where ASan global dead-stripping is off (the
 * Linux default) that registration roots read_cbs, which roots all three
 * callbacks and their whole call graph. The linker's dead-code strip then
 * keeps them, so their cross-unit daemon callees must resolve, even though
 * none of them is ever called: the harness calls only client_parse_request,
 * which is on no path to the read callbacks.
 *
 * The real fix is the -fsanitize-address-globals-dead-stripping flag the
 * tsapi_build ASan target passes, which lets the strip drop read_cbs (and
 * the whole kept graph), so no stub is referenced. These stubs are the
 * portable fallback that resolves the link if the global is still kept:
 * the exact set that survives varies with the compiler's inlining, so this
 * covers the full graph observed (a superset of any single toolchain's set).
 * Each stub is never executed; where a pointer argument is involved it
 * touches the first byte so a stray call would fault under ASan rather than
 * pass silently. None collides with a real symbol: no libubox object and no
 * other uhttpd unit is linked (decision D10).
 */
#define TS_TOUCH(p)  ((void)*(volatile const char *)(p))

void uh_handle_request(struct client *cl) { TS_TOUCH(cl); }
int  uh_first_tls_port(int family) { (void)family; return -1; }
bool uh_use_chunked(struct client *cl) { TS_TOUCH(cl); return false; }
char *uh_split_header(char *str) { TS_TOUCH(str); return NULL; }

void
uh_chunk_printf(struct client *cl, const char *format, ...)
{
    TS_TOUCH(cl);
    (void)format;
}

void
uh_chunk_vprintf(struct client *cl, const char *format, va_list arg)
{
    TS_TOUCH(cl);
    (void)format;
    (void)arg;
}

void uh_chunk_eof(struct client *cl) { TS_TOUCH(cl); }

bool uh_addr_rfc1918(struct uh_addr *addr) { TS_TOUCH(addr); return false; }

int
ustream_printf(struct ustream *s, const char *format, ...)
{
    TS_TOUCH(s);
    (void)format;
    return 0;
}

void ustream_consume(struct ustream *s, int len) { TS_TOUCH(s); (void)len; }

char *
ustream_get_read_buf(struct ustream *s, int *buflen)
{
    TS_TOUCH(s);
    if (buflen != NULL)
        *buflen = 0;
    return NULL;
}

int blob_buf_init(struct blob_buf *buf, int id) { TS_TOUCH(buf); (void)id; return 0; }

int
uloop_timeout_set(struct uloop_timeout *timeout, int msecs)
{
    TS_TOUCH(timeout);
    (void)msecs;
    return 0;
}

int uloop_timeout_cancel(struct uloop_timeout *timeout) { TS_TOUCH(timeout); return 0; }

#include "client.c"

int
LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    struct client cl;
    char *line;

    if (size == 0)
        return 0;

    /* A writable, NUL-terminated copy: strtok writes into it, and the real
     * caller hands client_parse_request a NUL-terminated request line. */
    line = (char *)malloc(size + 1);
    if (line == NULL)
        return 0;
    memcpy(line, data, size);
    line[size] = '\0';

    memset(&cl, 0, sizeof(cl));
    (void)client_parse_request(&cl, line);

    free(line);
    return 0;
}
