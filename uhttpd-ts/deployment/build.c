/** @file
 * @brief Deployment: the build manifest (REQ-DEP-1)
 *
 * The group prologue compiled the parse translation unit and linked the
 * consumer. This test checks the manifest: the parse-unit object exists
 * and is not empty, the consumer exists and is not empty, and a libubox
 * header is present (libubox was fetched for its headers and never built,
 * decision D10). A missing artifact is a deployment failure (decision D1).
 * The check uses tapi_fs_stat (tsf-fs), not a parsed ls.
 *
 * Copyright (C) 2026 Interpretica Unipessoal Lda
 *
 * @author Aleksandr Terentev <aleksandr.terentev@interpretica.io>
 */

#define TE_TEST_NAME    "deployment/build"

#include "te_config.h"

#include <string.h>

#include "tapi_test.h"
#include "tsapi_evo.h"
#include "tapi_fs.h"
#include "tsapi_agent.h"

#include "deploy.h"

static void
check_artifact(tapi_job_factory_t *factory, const char *path,
               const char *what)
{
    tapi_fs_entry entry;
    te_errno      rc;

    memset(&entry, 0, sizeof(entry));

    rc = tapi_fs_stat(factory, path, &entry);
    if (TE_RC_GET_ERROR(rc) == TE_ENOENT)
        TEST_VERDICT("deployment: the %s was not produced (%s)", what, path);
    CHECK_RC(rc);

    if (TAPI_FS_TYPE(entry.mode) != TAPI_FS_TYPE_REG)
    {
        tapi_fs_entry_free(&entry);
        TEST_VERDICT("deployment: the %s is not a regular file (%s)", what,
                     path);
    }
    if (entry.size == 0)
    {
        tapi_fs_entry_free(&entry);
        TEST_VERDICT("deployment: the %s is empty (%s)", what, path);
    }

    RING("deployment: %s present, %llu bytes (%s)", what,
         (unsigned long long)entry.size, path);
    tapi_fs_entry_free(&entry);
}

int
main(int argc, char **argv)
{
    rcf_rpc_server     *rpcs = NULL;
    tapi_job_factory_t *factory = NULL;

    TEST_START;

    tsapi_evo_analysis_hint(
        "Deployment manifest. The parse-unit object, the consumer and a "
        "libubox header the prologue produced must all exist and be "
        "non-empty (REQ-DEP-1).");

    TEST_STEP("Build a job factory on the IUT agent");
    CHECK_RC(tsapi_agent_iut_factory("pco_deploy_build", &rpcs, &factory));

    TEST_STEP("Check the parse-unit object artifact");
    check_artifact(factory, DEPLOY_PARSE_OBJ, "uhttpd parse-unit object");

    TEST_STEP("Check the consumer artifact");
    check_artifact(factory, DEPLOY_CONSUMER, "consumer");

    TEST_STEP("Check the libubox header (fetched headers-only, not built)");
    check_artifact(factory, DEPLOY_LIBUBOX_HDR, "libubox header");

    TEST_SUCCESS;

cleanup:

    tsapi_agent_factory_free(rpcs, factory);

    TEST_END;
}
