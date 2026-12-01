/** @file
 * @brief HTTP-conformance Group
 *
 * http-conf group epilogue: the runner stops its uhttpd per invocation;
 * nothing to clean up at group level.
 *
 * Copyright (C) 2026 Interpretica Unipessoal Lda
 *
 * @author Aleksandr Terentev <aleksandr.terentev@interpretica.io>
 */

#define TE_TEST_NAME "http-conf/epilogue"

#include "te_config.h"

#include "tapi_test.h"
#include "tsapi_evo.h"

int
main(int argc, char **argv)
{
    TEST_START;

    tsapi_evo_analysis_hint("http-conf group epilogue. Nothing to clean up.");

    TEST_STEP("Finalize the http-conf group");

    TEST_SUCCESS;

cleanup:

    TEST_END;
}
