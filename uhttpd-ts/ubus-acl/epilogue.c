/** @file
 * @brief ubus-ACL Group
 *
 * ubus-acl group epilogue: the runner tears its own ubusd/stub/uhttpd down per
 * invocation, so nothing is left to clean up at group level.
 *
 * Copyright (C) 2026 Interpretica Unipessoal Lda
 *
 * @author Aleksandr Terentev <aleksandr.terentev@interpretica.io>
 */

#define TE_TEST_NAME "ubus-acl/epilogue"

#include "te_config.h"

#include "tapi_test.h"
#include "tsapi_evo.h"

int
main(int argc, char **argv)
{
    TEST_START;

    tsapi_evo_analysis_hint(
        "ubus-acl group epilogue. The runner stops ubusd/stub/uhttpd per "
        "invocation; nothing to clean up at group level.");

    TEST_STEP("Finalize the ubus-acl group");

    TEST_SUCCESS;

cleanup:

    TEST_END;
}
