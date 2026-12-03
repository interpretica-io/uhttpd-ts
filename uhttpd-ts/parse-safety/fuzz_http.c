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

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <libubox/blobmsg.h>

/* The one real libubox symbol the kept parser references. Stub it. */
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
