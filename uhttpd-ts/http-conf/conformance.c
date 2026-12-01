/** @file
 * @brief HTTP-conformance Group
 *
 * Drive a battery of well-formed and malformed HTTP requests at a live uhttpd
 * DUT (http-audit/run.sh + http_probe) and assert the server behaved
 * conformantly: it answered a well-formed request, blocked path traversal,
 * rejected oversized/malformed requests, and stayed alive throughout.
 *
 * This is a live-conformance check of the request parser and path handling.
 * Both the qsdk and the unpatched builds resist the battery (the uhttpd
 * memory-safety defects are not remotely crash-triggerable via these request
 * shapes — see mem-safety for the unit-level controls), so both are expected
 * to pass; a regression that broke request handling would trip this.
 *
 * Copyright (C) 2026 Interpretica Unipessoal Lda
 *
 * @author Aleksandr Terentev <aleksandr.terentev@interpretica.io>
 */

#define TE_TEST_NAME "http-conf/conformance"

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
    const char *variant;
    te_string   ta = TE_STRING_INIT;
    te_string   out = TE_STRING_INIT;
    char        conf[16] = { 0 };
    int         exit_code = -1;

    TEST_START;

    TEST_STEP("Parse test parameters");
    TEST_GET_STRING_PARAM(variant);

    tsapi_evo_analysis_hint(
        "http-conf/conformance: drive a well-formed + malformed HTTP request "
        "battery at the live uhttpd DUT and assert it answered, blocked "
        "traversal, rejected malformed input, and stayed alive.");

    TEST_STEP("Find a Test Agent");
    if (uhttpd_mem_first_ta(&ta) != 0 || ta.ptr == NULL)
        TEST_SKIP("No Test Agent to bring the uhttpd DUT up on");

    TEST_STEP("Bring up uhttpd (%s) and run the HTTP probe battery", variant);
    CHECK_RC(uhttpd_run(ta.ptr, "http-audit/run.sh", variant, 120000, &out,
                        &exit_code));

    if (!kv_get(out.ptr != NULL ? out.ptr : "", "conformant", conf, sizeof(conf)))
        TEST_FAIL("http-audit runner produced no conformant result "
                  "(is the DUT built? scripts/build-dut.sh %s)", variant);

    RING("http-conf/conformance[%s]: conformant=%s", variant, conf);

    TEST_STEP("Verdict");
    if (strcmp(conf, "yes") != 0)
        TEST_FAIL("uhttpd non-conformant under the HTTP request battery");

    TEST_SUCCESS;

cleanup:

    te_string_free(&ta);
    te_string_free(&out);

    TEST_END;
}
