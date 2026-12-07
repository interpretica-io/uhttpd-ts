/** @file
 * @brief HTTP Group
 *
 * HTTP group epilogue.
 *
 * Copyright (C) 2025-2026 Interpretica Unipessoal Lda
 *
 * @author Maxim Menshikov <maxim.menshikov@interpretica.io>
 */

#define TE_TEST_NAME    "http/epilogue"

#include "te_config.h"
#include "tapi_test.h"

int
main(int argc, char **argv)
{
    TEST_START;
    TEST_STEP("Clean up HTTP group");
    /* Scenario runners clean up their own jobs per invocation. */
    TEST_SUCCESS;
cleanup:
    TEST_END;
}
