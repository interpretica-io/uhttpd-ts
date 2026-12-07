/** @file
 * @brief HTTP Group — basic functional HTTP
 *
 * Drives the real uhttpd over TCP and checks the status line for the common
 * request shapes: GET and HEAD of an existing document answer 200, a missing
 * document answers 404.  The served size of GET / is charted.
 *
 * Copyright (C) 2025-2026 Interpretica Unipessoal Lda
 * @author Maxim Menshikov <maxim.menshikov@interpretica.io>
 */

#define TE_TEST_NAME    "http/http_basic"

#include <stdlib.h>

#include "te_config.h"
#include "tapi_test.h"
#include "te_mi_log.h"
#include "uhttpd_ts.h"

#define HTTP_PORT   18091

int
main(int argc, char **argv)
{
    uhttpd_ts_ctx   ctx = {.factory = NULL};
    tapi_job_t     *ubusd = NULL;
    tapi_job_t     *uhttpd = NULL;
    int             status;
    int             bytes = 0;

    TEST_START;

    TEST_STEP("Initialise the context");
    CHECK_RC(uhttpd_ts_ctx_init(&ctx));

    TEST_STEP("Start ubusd and the fixed uhttpd build");
    CHECK_RC(uhttpd_ts_server_start(&ctx, "fixed", HTTP_PORT, 16, 10,
                                    &ubusd, &uhttpd));

    TEST_STEP("GET / answers 200");
    status = uhttpd_ts_req(&ctx, HTTP_PORT, "GET", "/", &bytes);
    if (status != 200)
        TEST_VERDICT("GET / returned %d, expected 200", status);
    RING("GET / -> 200, %d bytes", bytes);

    TEST_STEP("HEAD / answers 200");
    status = uhttpd_ts_req(&ctx, HTTP_PORT, "HEAD", "/", NULL);
    if (status != 200)
        TEST_VERDICT("HEAD / returned %d, expected 200", status);

    TEST_STEP("GET of a missing document answers 404");
    status = uhttpd_ts_req(&ctx, HTTP_PORT, "GET", "/does-not-exist.html",
                           NULL);
    if (status != 404)
        TEST_VERDICT("GET /does-not-exist.html returned %d, expected 404",
                     status);

    TEST_STEP("Chart the served size of GET /");
    uhttpd_ts_chart_point("uhttpd-http", TE_MI_MEAS_PPS, "get_root_bytes",
                          "uhttpd GET / response size (bytes)",
                          (double)bytes, TE_MI_MEAS_MULTIPLIER_PLAIN);

    TEST_SUCCESS;

cleanup:
    uhttpd_ts_job_kill(uhttpd);
    uhttpd_ts_job_kill(ubusd);
    uhttpd_ts_ctx_fini(&ctx);
    TEST_END;
}
