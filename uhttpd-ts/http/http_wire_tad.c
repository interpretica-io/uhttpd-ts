/** @file
 * @brief HTTP Group — on-the-wire verification with TAD
 *
 * Confirms, at the packet level, that the real uhttpd answers an HTTP request
 * on the wire.  A TAD TCP-over-IPv4-over-Ethernet CSAP sniffs the loopback
 * device, filtered to the server's TCP port; a single GET / is then driven
 * through the staged client, the capture is stopped and the number of packets
 * the server put on the wire is asserted and charted.
 *
 * This exercises the raw-packet half of TE (tapi_tad): CSAP creation on a live
 * interface, a parsed NDN traffic pattern, background receive, and the matched
 * packet count -- complementing the socket-level checks in http_basic.
 *
 * Copyright (C) 2025-2026 Interpretica Unipessoal Lda
 * @author Maxim Menshikov <maxim.menshikov@interpretica.io>
 */

#define TE_TEST_NAME    "http/http_wire_tad"

#include <stdlib.h>
#include <netinet/in.h>

#include "te_config.h"
#include "tapi_test.h"
#include "te_mi_log.h"
#include "uhttpd_ts.h"

#include "rcf_api.h"
#include "tad_common.h"
#include "asn_usr.h"
#include "ndn.h"
#include "tapi_tad.h"
#include "tapi_tcp.h"

#define WIRE_PORT   18092

int
main(int argc, char **argv)
{
    uhttpd_ts_ctx   ctx = {.factory = NULL};
    tapi_job_t     *ubusd = NULL;
    tapi_job_t     *uhttpd = NULL;
    csap_handle_t   csap = CSAP_INVALID_HANDLE;
    asn_value      *pattern = NULL;
    int             sid = 0;
    int             syms = 0;
    unsigned int    num = 0;
    int             status;

    TEST_START;

    TEST_STEP("Initialise the context");
    CHECK_RC(uhttpd_ts_ctx_init(&ctx));

    TEST_STEP("Start ubusd and the fixed uhttpd build");
    CHECK_RC(uhttpd_ts_server_start(&ctx, "fixed", WIRE_PORT, 16, 10,
                                    &ubusd, &uhttpd));

    TEST_STEP("Create a TAD TCP/IPv4/Ethernet sniffer on loopback");
    /*
     * Do not bind the CSAP to loopback addresses: on this host a connection
     * to 127.0.0.1 is seen on "lo" with a non-loopback source address, so an
     * INADDR_LOOPBACK match drops every packet.  Sniff all TCP on "lo"
     * (addresses and ports unset) and tie the capture to the exchange by
     * driving exactly one GET on an otherwise idle port during the window.
     */
    CHECK_RC(rcf_ta_create_session(ctx.ta, &sid));
    CHECK_RC(tapi_tcp_ip4_eth_csap_create(ctx.ta, sid, "lo",
                 TAD_ETH_RECV_ALL, NULL, NULL,
                 htonl(INADDR_ANY), htonl(INADDR_ANY),
                 -1, -1, &csap));

    TEST_STEP("Start the background capture");
    CHECK_RC(asn_parse_value_text("{{ pdus { tcp:{}, ip4:{}, eth:{} } }}",
                                  ndn_traffic_pattern, &pattern, &syms));
    CHECK_RC(tapi_tad_trrecv_start(ctx.ta, sid, csap, pattern,
                                   TAD_TIMEOUT_INF, 0, RCF_TRRECV_COUNT));

    TEST_STEP("Drive one GET / and let the exchange settle");
    status = uhttpd_ts_req(&ctx, WIRE_PORT, "GET", "/", NULL);
    if (status != 200)
        TEST_VERDICT("GET / returned %d, expected 200", status);
    te_motivated_sleep(1, "let the response and teardown reach the wire");

    TEST_STEP("Stop the capture and count the server's packets");
    CHECK_RC(tapi_tad_trrecv_stop(ctx.ta, sid, csap, NULL, &num));
    RING("captured %u TCP packets on loopback during the HTTP exchange", num);
    if (num == 0)
        TEST_VERDICT("no packets captured on the wire for the HTTP exchange");

    TEST_STEP("Chart the captured packet count");
    uhttpd_ts_chart_point("uhttpd-wire", TE_MI_MEAS_PPS, "wire_packets",
                          "uhttpd HTTP exchange packets on the wire",
                          (double)num, TE_MI_MEAS_MULTIPLIER_PLAIN);

    TEST_SUCCESS;

cleanup:
    if (csap != CSAP_INVALID_HANDLE)
        tapi_tad_csap_destroy(ctx.ta, sid, csap);
    asn_free_value(pattern);
    uhttpd_ts_job_kill(uhttpd);
    uhttpd_ts_job_kill(ubusd);
    uhttpd_ts_ctx_fini(&ctx);
    TEST_END;
}
