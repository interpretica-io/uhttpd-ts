/** @file
 * @brief ubus-ACL Group
 *
 * Bring up uhttpd's mod-ubus HTTP->ubus JSON-RPC bridge and check whether an
 * unauthenticated HTTP client can reach a system ubus method. The suite-level
 * runner (ubus-audit/run.sh) starts ubusd + a stub ubus service + uhttpd and
 * POSTs a JSON-RPC call as the anonymous session; this test turns its
 * key=value result into a verdict.
 *
 *   mode=secure : uhttpd authenticates against the ubus session API; the call
 *                 must be BLOCKED (the shipped, safe configuration).
 *   mode=noauth : uhttpd started with -a (ubus_noauth) — the known-bad control;
 *                 the call is ALLOWED, exposing system RPC to the LAN
 *                 unauthenticated. The TRC expects this iteration to FAIL.
 *
 * Copyright (C) 2026 Interpretica Unipessoal Lda
 *
 * @author Aleksandr Terentev <aleksandr.terentev@interpretica.io>
 */

#define TE_TEST_NAME "ubus-acl/access"

#include "te_config.h"

#include <string.h>

#include "te_string.h"
#include "tapi_test.h"

#include "tsapi_evo.h"
#include "uhttpd_mem.h"

/** Read the value of a `key=value` line from @p out into @p val (vlen). */
static bool
kv_get(const char *out, const char *key, char *val, size_t vlen)
{
    const char *p = out;
    size_t      klen = strlen(key);

    while (p != NULL && *p != '\0')
    {
        if ((p == out || p[-1] == '\n') &&
            strncmp(p, key, klen) == 0 && p[klen] == '=')
        {
            const char *v = p + klen + 1;
            const char *e = strchr(v, '\n');
            size_t      n = (e != NULL) ? (size_t)(e - v) : strlen(v);

            if (n >= vlen)
                n = vlen - 1;
            memcpy(val, v, n);
            val[n] = '\0';
            return true;
        }
        p = strchr(p, '\n');
        if (p != NULL)
            p++;
    }
    return false;
}

int
main(int argc, char **argv)
{
    const char *mode;
    te_string   ta = TE_STRING_INIT;
    te_string   out = TE_STRING_INIT;
    char        call[32] = { 0 };
    int         exit_code = -1;

    TEST_START;

    TEST_STEP("Parse test parameters");
    TEST_GET_STRING_PARAM(mode);

    tsapi_evo_analysis_hint(
        "ubus-acl/access: drive uhttpd's mod-ubus HTTP->ubus JSON-RPC bridge "
        "with an anonymous session and report whether the call reaches a system "
        "ubus method. The shipped (secure) config blocks it; the -a (noauth) "
        "control allows it, exposing system RPC to the LAN unauthenticated.");

    TEST_STEP("Find a Test Agent");
    if (uhttpd_mem_first_ta(&ta) != 0 || ta.ptr == NULL)
        TEST_SKIP("No Test Agent to bring the mod-ubus bridge up on");

    TEST_STEP("Bring up the bridge and probe an unauthenticated call (%s)", mode);
    CHECK_RC(uhttpd_run(ta.ptr, "ubus-audit/run.sh", mode, 120000, &out,
                        &exit_code));

    if (!kv_get(out.ptr != NULL ? out.ptr : "", "ubus_call", call, sizeof(call)))
        TEST_FAIL("ubus-audit runner produced no ubus_call result "
                  "(is the DUT built? scripts/build-dut.sh qsdk)");

    RING("ubus-acl/access[%s]: ubus_call=%s", mode, call);

    TEST_STEP("Verdict");
    if (strcmp(call, "allowed") == 0)
        TEST_FAIL("unauthenticated ubus-rpc call allowed");
    if (strcmp(call, "blocked") != 0)
        TEST_FAIL("ubus-audit probe error: ubus_call=%s", call);

    TEST_SUCCESS;

cleanup:

    te_string_free(&ta);
    te_string_free(&out);

    TEST_END;
}
