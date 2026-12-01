/** @file
 * @brief Memory-safety Group
 *
 * mem-safety group epilogue: the harness is stateless (each run compiles and
 * runs in its own temp dir and cleans up), so nothing is left to tear down.
 *
 * Copyright (C) 2026 Interpretica Unipessoal Lda
 *
 * @author Aleksandr Terentev <aleksandr.terentev@interpretica.io>
 */

#define TE_TEST_NAME "mem-safety/epilogue"

#include "te_config.h"

#include "tapi_test.h"
#include "tsapi_evo.h"

int
main(int argc, char **argv)
{
    TEST_START;

    tsapi_evo_analysis_hint(
        "mem-safety group epilogue. The harness is stateless; nothing to "
        "clean up at group level.");

    TEST_STEP("Finalize the mem-safety group");

    TEST_SUCCESS;

cleanup:

    TEST_END;
}
