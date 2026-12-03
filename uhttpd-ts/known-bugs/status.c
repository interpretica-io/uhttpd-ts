/** @file
 * @brief Known-bugs: status of the parse-path findings
 *
 * No memory-safety defect reproduces in the uhttpd HTTP request-line parser
 * (client_parse_request) at the pinned revision (docs/findings-intake.md).
 * The pin is the QSDK-hardened uhttpd: the request-parser patches are
 * applied (0002 base-10 Content-Length, 0003 transfer_chunked overflow
 * guard, 0010 safe Content-Length), and the request-line tokenization has
 * no bounds defect of its own.
 *
 * The QSDK patch set does fix two memory-safety defects, but both are in
 * utils.c, not in the request parser under test: patch 0007 (a one-byte
 * overflow write in uh_urldecode) and patch 0009 (an off-by-one
 * out-of-bounds read in uh_b64decode). These are decoder-helper defects,
 * not request-line parse defects, and the earlier uhttpd-ts suite covered
 * them with an unpatched control. They are out of scope for this
 * request-parser rebuild (docs/decisions.md D11). The live ubus-acl and
 * http-conf behaviours the earlier suite exercised are dynamic daemon
 * properties, also out of scope (D12).
 *
 * This single test records that status in the report, so the absence of a
 * reproduction is explicit rather than silent. If a defect is later found
 * in the request-parse path (for example by the fuzz campaign, decision
 * D7), a reproduce test is added here, generating the crashing input at run
 * time and never committing it (decision D5), with a stable verdict that
 * conf/trc.xml carries as result="FAILED" while the defect is open.
 *
 * Copyright (C) 2026 Interpretica Unipessoal Lda
 *
 * @author Aleksandr Terentev <aleksandr.terentev@interpretica.io>
 */

#define TE_TEST_NAME    "known-bugs/status"

#include "te_config.h"

#include "tapi_test.h"
#include "tsapi_evo.h"

int
main(int argc, char **argv)
{
    TEST_START;

    tsapi_evo_analysis_hint(
        "No memory-safety defect reproduces in the request-line parser at "
        "this pin. The QSDK decoder fixes (patches 0007, 0009) are in "
        "utils.c, out of scope for this parser rebuild. This test records "
        "that status.");

    TEST_STEP("Record that no request-parse defect reproduces at the pin");
    RING("known-bugs: no memory-safety defect reproduces in the uhttpd "
         "request-line parser (client_parse_request) at the pinned revision "
         "(docs/findings-intake.md); the group holds no reproduction");

    TEST_SUCCESS;

cleanup:

    TEST_END;
}
