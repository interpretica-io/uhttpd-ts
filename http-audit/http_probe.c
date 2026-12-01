// SPDX-License-Identifier: Apache-2.0
// Copyright (C) 2026 Interpretica Unipessoal Lda
//
// http-audit probe: a self-contained HTTP client (no TE dependency) that drives
// a battery of well-formed and malformed requests at a live uhttpd DUT and
// reports what happened, so the TE test can turn it into a conformance verdict.
// It is also a standalone repro: `http_probe <host> <port>`.
//
// The checks exercise the request parser and path handling — the daemon's
// front-door attack surface — and confirm the server is still alive afterwards
// (a crash, e.g. on the AddressSanitizer "unpatched" control, shows up as
// server_alive=no). Output is one key=value line per measurement.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <netinet/in.h>
#include <arpa/inet.h>

/* Send raw bytes to host:port, read the response into resp (NUL-terminated).
 * Returns the number of bytes read, or -1 if the connection could not be made
 * or failed (a dead server). */
static int
http_xchg(const char *host, int port, const char *req, size_t reqlen,
          char *resp, size_t resplen)
{
    struct sockaddr_in sa;
    struct timeval     tv = { .tv_sec = 3, .tv_usec = 0 };
    int                fd;
    ssize_t            n;
    size_t             total = 0;

    fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0)
        return -1;
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

    memset(&sa, 0, sizeof(sa));
    sa.sin_family = AF_INET;
    sa.sin_port = htons((unsigned short)port);
    inet_pton(AF_INET, host, &sa.sin_addr);

    if (connect(fd, (struct sockaddr *)&sa, sizeof(sa)) != 0) {
        close(fd);
        return -1;
    }
    if (write(fd, req, reqlen) < 0) {
        close(fd);
        return -1;
    }
    while (total + 1 < resplen &&
           (n = read(fd, resp + total, resplen - total - 1)) > 0)
        total += (size_t)n;
    resp[total] = '\0';
    close(fd);
    return (int)total;
}

/* Parse the numeric status from an "HTTP/1.x NNN ..." response; 0 if none. */
static int
http_status(const char *resp)
{
    const char *p = strchr(resp, ' ');

    return (p != NULL) ? atoi(p + 1) : 0;
}

/* One check: send req, print "<key>_status=NNN" (or _closed=yes if the server
 * dropped/refused the connection). */
static void
check(const char *host, int port, const char *key,
      const char *req, size_t reqlen)
{
    char resp[8192];
    int  n = http_xchg(host, port, req, reqlen, resp, sizeof(resp));

    if (n < 0)
        printf("%s_closed=yes\n", key);
    else
        printf("%s_status=%d\n", key, http_status(resp));
}

int
main(int argc, char **argv)
{
    const char *host = (argc > 1) ? argv[1] : "127.0.0.1";
    int         port = (argc > 2) ? atoi(argv[2]) : 80;
    char       *big;
    char        resp[1024];

    /* 1. Well-formed baseline: must answer 2xx/3xx/4xx cleanly. */
    {
        const char *r = "GET / HTTP/1.1\r\nHost: dut\r\nConnection: close\r\n\r\n";
        check(host, port, "wellformed", r, strlen(r));
    }

    /* 2. Path traversal: must not escape the docroot (expect 4xx, not 200). */
    {
        const char *r = "GET /../../../../../../etc/passwd HTTP/1.0\r\n\r\n";
        check(host, port, "traversal", r, strlen(r));
    }

    /* 3. Overlong request URI: must be rejected/closed, never a crash. */
    {
        size_t sz = 70000;
        big = malloc(sz + 64);
        if (big != NULL) {
            int len = sprintf(big, "GET /");
            memset(big + len, 'A', sz);
            len += (int)sz;
            len += sprintf(big + len, " HTTP/1.0\r\n\r\n");
            check(host, port, "overlong_uri", big, (size_t)len);
            free(big);
        }
    }

    /* 4. Malformed Content-Length: negative and absurd values. */
    {
        const char *r = "POST / HTTP/1.1\r\nHost: dut\r\n"
                        "Content-Length: -1\r\nConnection: close\r\n\r\nX";
        check(host, port, "neg_clen", r, strlen(r));
    }
    {
        const char *r = "POST / HTTP/1.1\r\nHost: dut\r\n"
                        "Content-Length: 999999999999999\r\n"
                        "Connection: close\r\n\r\nX";
        check(host, port, "huge_clen", r, strlen(r));
    }

    /* 5. Bogus chunked body (exercises the transfer-chunked counter path). */
    {
        const char *r = "POST / HTTP/1.1\r\nHost: dut\r\n"
                        "Transfer-Encoding: chunked\r\nConnection: close\r\n\r\n"
                        "ffffffff\r\nAAAA\r\n0\r\n\r\n";
        check(host, port, "bad_chunk", r, strlen(r));
    }

    /* 6. Liveness: after the battery, a well-formed request must still work.
     *    server_alive=no means the DUT died on one of the above (e.g. ASan). */
    {
        const char *r = "GET / HTTP/1.1\r\nHost: dut\r\nConnection: close\r\n\r\n";
        int n = http_xchg(host, port, r, strlen(r), resp, sizeof(resp));
        printf("server_alive=%s\n", (n > 0 && http_status(resp) > 0) ? "yes" : "no");
    }

    return 0;
}
