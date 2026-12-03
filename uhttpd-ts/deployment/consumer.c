/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright (C) 2026 Interpretica Unipessoal Lda */
/*
 * A minimal consumer of the uhttpd HTTP request-line parser, the way the
 * server uses it: hand one request line to client_parse_request and let it
 * tokenize the method, the URL and the version and classify the request. It
 * is built and linked by the deployment group (decision D1) against the
 * pinned, patched client.c, with dead-code strip (decision D10), to prove
 * the parse unit builds, the entry links, and a valid request line parses.
 * It is not a test on its own; the smoke test runs it traced.
 *
 * client_parse_request is static in client.c, so this consumer #includes
 * client.c and calls it in the same translation unit. The only cross-unit
 * symbol the kept parser references is blobmsg_add_field (blobmsg_add_string
 * is static inline in <libubox/blobmsg.h> and inlines to it); it is stubbed
 * below, so no libubox object is built or linked (decision D10). The stub
 * reads the value bytes so a bad pointer from the parser would still fault.
 * The unit is compiled without -DHAVE_UBUS, so uhttpd.h pulls in only the
 * libubox headers.
 *
 * Exit 0 when a valid request line classifies as a header-reading request
 * (CLIENT_STATE_HEADER), 1 otherwise.
 */

#include <stddef.h>
#include <stdio.h>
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
main(void)
{
    struct client cl;
    char line[] = "GET /index.html HTTP/1.1";
    int state;

    memset(&cl, 0, sizeof(cl));
    state = client_parse_request(&cl, line);
    if (state != CLIENT_STATE_HEADER)
    {
        fprintf(stderr, "consumer: a valid request line did not classify as "
                        "a header-reading request (state %d)\n", state);
        return 1;
    }

    printf("consumer: parsed a valid HTTP request line (method %d, version %d)\n",
           cl.request.method, cl.request.version);
    return 0;
}
