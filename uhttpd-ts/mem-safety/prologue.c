/** @file
 * @brief Memory-safety Group
 *
 * mem-safety group prologue: make sure there is a Test Agent to run the
 * mem-audit harness on, and skip the group otherwise.
 *
 * Copyright (C) 2026 Interpretica Unipessoal Lda
 *
 * @author Aleksandr Terentev <aleksandr.terentev@interpretica.io>
 */

#define TE_TEST_NAME "mem-safety/prologue"

#include "te_config.h"

#include "te_string.h"
#include "tapi_test.h"

#include "tsapi_evo.h"
#include "uhttpd_mem.h"

int
main(int argc, char **argv)
{
    te_string ta = TE_STRING_INIT;

    TEST_START;

    tsapi_evo_analysis_hint(
        "mem-safety group prologue. Checking a Test Agent is available to run "
        "the mem-audit AddressSanitizer harness (mem-audit/run.sh).");

    TEST_STEP("Find a Test Agent");
    if (uhttpd_mem_first_ta(&ta) != 0 || ta.ptr == NULL)
        TEST_SKIP("No Test Agent to run the mem-audit harness on");

    TEST_SUCCESS;

cleanup:

    te_string_free(&ta);

    TEST_END;
}
