/** @file
 * @brief Security Group — request-body stall DoS, live-daemon A/B
 *
 * Regression for the unauthenticated slow-body denial of service.  uhttpd
 * bounds the header phase with network_timeout but arms no timeout while a
 * request body is read; the ubus bridge accepts a POST body with no deadline
 * of its own, so a client that completes its headers, announces a body and
 * then stalls keeps its connection -- and its client slot -- indefinitely.
 * uhttpd is single threaded with a fixed slot cap and no per-peer limit, so a
 * handful of stalled connections exhaust max_connections and deny service to
 * everyone until the attacker leaves.
 *
 * This test drives the REAL daemon.  It brings up a private ubusd and the
 * selected uhttpd build on the agent, measures baseline availability, pins all
 * max_connections slots with stalled POST /ubus bodies (the uhttpd_dos "hold"
 * client), waits past network_timeout and measures availability again.
 *
 * Verdict (A/B), charted as the availability percentage under attack:
 *   build=vuln  : service MUST be denied (0 of the probes answered) -- the
 *                 known-bad control.  If it stays up, the stall is no longer
 *                 effective and the test fails.
 *   build=fixed : service MUST stay up (every probe answered) -- the stalled
 *                 connections are reclaimed after network_timeout.
 *
 * Copyright (C) 2025-2026 Interpretica Unipessoal Lda
 * @author Maxim Menshikov <maxim.menshikov@interpretica.io>
 */

#define TE_TEST_NAME    "security/body_timeout_dos"

#include <stdlib.h>
#include <string.h>

#include "te_config.h"
#include "tapi_test.h"
#include "te_mi_log.h"
#include "uhttpd_ts.h"

/* localhost port and slot/timeout budget for the run */
#define DOS_PORT          18090
#define DOS_MAX_CONN      4
#define DOS_NET_TIMEOUT   8      /* seconds */
#define DOS_PROBES        5

int
main(int argc, char **argv)
{
    const char     *build;
    uhttpd_ts_ctx   ctx = {.factory = NULL};
    tapi_job_t     *ubusd = NULL;
    tapi_job_t     *uhttpd = NULL;
    tapi_job_t     *hold = NULL;
    char            dos[320];
    char            ld[320];
    const char     *env[2];
    char            sport[16], sn[16], ssec[16];
    int             baseline;
    int             under_attack;
    double          availability;

    TEST_START;
    TEST_STEP("Parse parameters");
    TEST_GET_STRING_PARAM(build);          /* vuln | fixed */

    TEST_STEP("Initialise the context and build the real uhttpd (vuln+fixed)");
    CHECK_RC(uhttpd_ts_ctx_init(&ctx));
    CHECK_RC(uhttpd_ts_build_tools(&ctx));

    TEST_STEP("Start ubusd and the %s uhttpd build", build);
    CHECK_RC(uhttpd_ts_server_start(&ctx, build, DOS_PORT, DOS_MAX_CONN,
                                    DOS_NET_TIMEOUT, &ubusd, &uhttpd));

    TEST_STEP("Measure baseline availability (no attack)");
    baseline = uhttpd_ts_probe(&ctx, DOS_PORT, DOS_PROBES);
    RING("build=%s baseline served=%d/%d", build, baseline, DOS_PROBES);
    if (baseline != DOS_PROBES)
        TEST_VERDICT("the %s server did not serve a clean baseline (%d/%d)",
                     build, baseline, DOS_PROBES);

    TEST_STEP("Pin every client slot with stalled POST /ubus bodies");
    uhttpd_ts_dos_bin(&ctx, dos, sizeof(dos));
    uhttpd_ts_env(&ctx, ld, sizeof(ld), env);
    TE_SPRINTF(sport, "%d", DOS_PORT);
    TE_SPRINTF(sn, "%d", DOS_MAX_CONN);
    TE_SPRINTF(ssec, "%d", DOS_NET_TIMEOUT * 10);   /* hold well past timeout */
    {
        const char *a[] = { dos, ctx.host, sport, "hold", sn, ssec, NULL };
        CHECK_RC(uhttpd_ts_job_spawn(&ctx, a, env, &hold));
    }

    TEST_STEP("Wait past network_timeout, then measure availability");
    te_motivated_sleep(DOS_NET_TIMEOUT + 2, "let an honest body time out");
    under_attack = uhttpd_ts_probe(&ctx, DOS_PORT, DOS_PROBES);
    availability = 100.0 * under_attack / DOS_PROBES;
    RING("build=%s under_attack served=%d/%d (%.0f%%)", build, under_attack,
         DOS_PROBES, availability);

    TEST_STEP("Chart availability under the stall attack");
    uhttpd_ts_chart_point("uhttpd-dos", TE_MI_MEAS_PPS, "availability_pct",
                          "uhttpd availability under slow-body stall (%)",
                          availability, TE_MI_MEAS_MULTIPLIER_PLAIN);

    TEST_STEP("Assert the A/B regression verdict");
    if (strcmp(build, "vuln") == 0)
    {
        if (under_attack != 0)
            TEST_VERDICT("vulnerable uhttpd kept serving under the stall "
                         "(%d/%d) -- the slot exhaustion is no longer "
                         "reachable", under_attack, DOS_PROBES);
    }
    else
    {
        if (under_attack != DOS_PROBES)
            TEST_VERDICT("fixed uhttpd lost availability under the stall "
                         "(%d/%d) -- the body-read timeout regressed",
                         under_attack, DOS_PROBES);
    }

    TEST_SUCCESS;

cleanup:
    uhttpd_ts_job_kill(hold);
    uhttpd_ts_job_kill(uhttpd);
    uhttpd_ts_job_kill(ubusd);
    uhttpd_ts_ctx_fini(&ctx);
    TEST_END;
}
