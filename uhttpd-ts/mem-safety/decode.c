/** @file
 * @brief Memory-safety Group
 *
 * Run the mem-audit AddressSanitizer unit harness against a uhttpd DUT
 * variant and report whether its utils.c decoders carry the defects QSDK's
 * patch set fixes. The harness drives uh_urldecode and uh_b64decode out of
 * bounds with crafted inputs; the QSDK build (pin + patches) stays clean,
 * the unpatched control trips ASan. QSDK CVE-class ground truth:
 *   - uh_urldecode one-byte overflow  -> QSDK patch 0007
 *   - uh_b64decode off-by-one OOB read -> QSDK patch 0009
 *
 * Copyright (C) 2026 Interpretica Unipessoal Lda
 *
 * @author Aleksandr Terentev <aleksandr.terentev@interpretica.io>
 */

#define TE_TEST_NAME "mem-safety/decode"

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
    char        ul[16] = { 0 };
    char        b64[16] = { 0 };
    int         exit_code = -1;
    bool        ul_trip;
    bool        b64_trip;

    TEST_START;

    TEST_STEP("Parse test parameters");
    TEST_GET_STRING_PARAM(variant);

    tsapi_evo_analysis_hint(
        "mem-safety/decode: run the ASan unit harness on uhttpd utils.c "
        "(uh_urldecode, uh_b64decode) for the DUT build variant. The QSDK "
        "build is clean; the unpatched control trips both (patches 0007, 0009).");

    TEST_STEP("Find a Test Agent");
    if (uhttpd_mem_first_ta(&ta) != 0 || ta.ptr == NULL)
        TEST_SKIP("No Test Agent to run the mem-audit harness on");

    TEST_STEP("Run the mem-audit harness for the '%s' variant", variant);
    CHECK_RC(uhttpd_mem_run(ta.ptr, variant, 600000, &out, &exit_code));

    if (!kv_get(out.ptr != NULL ? out.ptr : "", "urldecode", ul, sizeof(ul)) ||
        !kv_get(out.ptr != NULL ? out.ptr : "", "b64decode", b64, sizeof(b64)))
        TEST_FAIL("mem-audit harness produced no urldecode/b64decode result "
                  "(is the DUT built? scripts/build-dut.sh %s)", variant);

    ul_trip = (strcmp(ul, "trip") == 0);
    b64_trip = (strcmp(b64, "trip") == 0);

    RING("mem-safety/decode[%s]: urldecode=%s b64decode=%s", variant, ul, b64);

    TEST_STEP("Verdict");
    if (ul_trip || b64_trip)
        TEST_FAIL("memory-safety defects present: urldecode=%s b64decode=%s",
                  ul, b64);

    TEST_SUCCESS;

cleanup:

    te_string_free(&ta);
    te_string_free(&out);

    TEST_END;
}
