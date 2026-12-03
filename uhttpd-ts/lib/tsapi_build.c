/** @file
 * @brief Shared build area, source fetch and patch (decisions D1, D10)
 *
 * Copyright (C) 2026 Interpretica Unipessoal Lda
 *
 * @author Aleksandr Terentev <aleksandr.terentev@interpretica.io>
 */

#include "te_config.h"

#include <string.h>

#include "te_defs.h"
#include "te_errno.h"
#include "te_string.h"
#include "logger_api.h"
#include "tapi_job.h"
#include "tapi_cc.h"
#include "tapi_devtool.h"
#include "tapi_fs.h"

#include "tsapi_build.h"

/* A build step may be slow; borrow the devtool default generously. */
#define TSAPI_BUILD_TIMEOUT_MS  300000

/* The parse unit compiles the way the recipe compiles it, minus the
 * optional integrations: no ubus, no TLS, no ucode. Without -DHAVE_UBUS
 * uhttpd.h pulls in only the libubox headers (no libubus, no json-c). */
#define TSAPI_C_STD             "gnu11"

/* The vendored QSDK patches (win_qsdk.common.1.0.r50), applied in order. */
static const char *const tsapi_qsdk_patches[] = {
    "dut/qsdk-r50/patches/0001-ubus-unregister-ubus-subscriber-on-HTTP-client-disco.patch",
    "dut/qsdk-r50/patches/0002-client-use-base-10-parsing-for-Content-Length-header.patch",
    "dut/qsdk-r50/patches/0003-client-prevent-transfer_chunked-counter-overflow.patch",
    "dut/qsdk-r50/patches/0004-client-match-Host-and-URL-attributes-exactly-in-tls_.patch",
    "dut/qsdk-r50/patches/0005-proc-store-CGI-Status-message-per-client-instead-of-.patch",
    "dut/qsdk-r50/patches/0006-utils-client-cast-char-to-unsigned-before-passing-to.patch",
    "dut/qsdk-r50/patches/0007-utils-fix-one-byte-overflow-in-uh_urldecode.patch",
    "dut/qsdk-r50/patches/0008-file-bail-out-of-file_write_cb-on-read-error.patch",
    "dut/qsdk-r50/patches/0009-utils-fix-off-by-one-out-of-bounds-read-in-uh_b64dec.patch",
    "dut/qsdk-r50/patches/0010-client-parse-Content-Length-safely.patch",
};

te_errno
tsapi_build_run_prog(tapi_job_factory_t *factory, const char **argv,
                     int *code)
{
    tapi_job_t             *job = NULL;
    tapi_job_status_t       status = { .type = TAPI_JOB_STATUS_UNKNOWN };
    tapi_job_simple_desc_t  desc = {
        .program = argv[0],
        .argv = argv,
        .job_loc = &job,
    };
    te_errno rc;

    rc = tapi_job_simple_create(factory, &desc);
    if (rc != 0)
        return rc;
    rc = tapi_job_start(job);
    if (rc == 0)
        rc = tapi_job_wait(job, TSAPI_BUILD_TIMEOUT_MS, &status);
    if (rc == 0 && code != NULL)
        *code = (status.type == TAPI_JOB_STATUS_EXITED) ? status.value : -1;
    (void)tapi_job_destroy(job, TSAPI_BUILD_TIMEOUT_MS);
    return rc;
}

te_errno
tsapi_build_mkdirs(tapi_job_factory_t *factory)
{
    const char *argv[] = { "mkdir", "-p", TSAPI_BUILD_SRC, TSAPI_BUILD_OUT,
                           NULL };
    int      code = -1;
    te_errno rc;

    rc = tsapi_build_run_prog(factory, argv, &code);
    if (rc != 0)
        return rc;
    if (code != 0)
    {
        ERROR("mkdir of the build area exited %d", code);
        return TE_RC(TE_TAPI, TE_ESHCMD);
    }
    return 0;
}

te_errno
tsapi_build_fetch(tapi_job_factory_t *factory, const char *url,
                  const char *dir, const char *sha)
{
    const char *clone[] = { "git", "clone", "--quiet", url, dir, NULL };
    const char *checkout[] = { "git", "-C", dir, "checkout", "--quiet", sha,
                               NULL };
    const char *fetch_sha[] = { "git", "-C", dir, "fetch", "--quiet",
                                "origin", sha, NULL };
    int      code = -1;
    te_errno rc;

    /* A re-run finds the directory already cloned; that is not an error. */
    (void)tsapi_build_run_prog(factory, clone, &code);

    rc = tsapi_build_run_prog(factory, checkout, &code);
    if (rc == 0 && code == 0)
        return 0;

    /* The pin may be newer than the default clone depth; fetch it, retry. */
    rc = tsapi_build_run_prog(factory, fetch_sha, &code);
    if (rc != 0)
        return rc;
    if (code != 0)
    {
        ERROR("cannot fetch %s at %s (exit %d)", url, sha, code);
        return TE_RC(TE_TAPI, TE_ESHCMD);
    }
    rc = tsapi_build_run_prog(factory, checkout, &code);
    if (rc != 0)
        return rc;
    if (code != 0)
    {
        ERROR("cannot checkout %s at %s (exit %d)", url, sha, code);
        return TE_RC(TE_TAPI, TE_ESHCMD);
    }
    return 0;
}

te_errno
tsapi_build_apply_patches(tapi_job_factory_t *factory, const char *topdir)
{
    tapi_fs_entry stamp;
    size_t        i;
    int           code = -1;
    te_errno      rc;

    /* Idempotent: skip if the stamp shows the patches are already in. */
    memset(&stamp, 0, sizeof(stamp));
    rc = tapi_fs_stat(factory, TSAPI_PATCH_STAMP, &stamp);
    if (rc == 0)
    {
        tapi_fs_entry_free(&stamp);
        RING("QSDK patches already applied (stamp present)");
        return 0;
    }
    if (TE_RC_GET_ERROR(rc) != TE_ENOENT)
        return rc;

    for (i = 0; i < TE_ARRAY_LEN(tsapi_qsdk_patches); i++)
    {
        te_string   path = TE_STRING_INIT;
        const char *argv[] = { "patch", "-p1", "-d", TSAPI_UHTTPD_SRC,
                               "-i", NULL, NULL };

        te_string_append(&path, "%s/%s", topdir, tsapi_qsdk_patches[i]);
        argv[5] = path.ptr;

        rc = tsapi_build_run_prog(factory, argv, &code);
        if (rc == 0 && code != 0)
            rc = TE_RC(TE_TAPI, TE_ESHCMD);
        if (rc != 0)
        {
            ERROR("cannot apply %s (exit %d)", path.ptr, code);
            te_string_free(&path);
            return rc;
        }
        te_string_free(&path);
    }

    {
        const char *touch[] = { "touch", TSAPI_PATCH_STAMP, NULL };

        rc = tsapi_build_run_prog(factory, touch, &code);
        if (rc == 0 && code != 0)
            rc = TE_RC(TE_TAPI, TE_ESHCMD);
    }
    return rc;
}

te_errno
tsapi_build_prepare(tapi_job_factory_t *factory, const char *topdir)
{
    te_errno rc;

    rc = tsapi_build_mkdirs(factory);
    if (rc != 0)
        return rc;
    /* libubox is cloned for its headers only; it is never built (its cmake
     * hard-requires json-c, which the lab host lacks; see umdns-ts). */
    rc = tsapi_build_fetch(factory, TSAPI_LIBUBOX_URL, TSAPI_LIBUBOX_SRC,
                           TSAPI_LIBUBOX_SHA);
    if (rc != 0)
        return rc;
    rc = tsapi_build_fetch(factory, TSAPI_UHTTPD_URL, TSAPI_UHTTPD_SRC,
                           TSAPI_UHTTPD_SHA);
    if (rc != 0)
        return rc;
    return tsapi_build_apply_patches(factory, topdir);
}

te_errno
tsapi_build_parse_object(tapi_job_factory_t *factory)
{
    const char *sources[] = { TSAPI_PARSE_TU };
    const char *includes[] = { TSAPI_UHTTPD_INC, TSAPI_LIBUBOX_INC };
    const char *defines[] = { "_GNU_SOURCE" };
    const char *cflags[] = { "-ffunction-sections", "-fdata-sections" };
    tapi_cc_opt  opt = tapi_cc_default_opt;
    tapi_cc_app *app = NULL;
    te_errno     rc;

    opt.sources = sources;
    opt.n_sources = TE_ARRAY_LEN(sources);
    opt.include_dirs = includes;
    opt.n_include_dirs = TE_ARRAY_LEN(includes);
    opt.defines = defines;
    opt.n_defines = TE_ARRAY_LEN(defines);
    opt.cflags = cflags;
    opt.n_cflags = TE_ARRAY_LEN(cflags);
    opt.compile_only = true;
    opt.std = TSAPI_C_STD;
    opt.output = TSAPI_PARSE_OBJ;
    opt.workdir = TSAPI_BUILD_OUT;

    rc = tapi_cc_do(factory, &opt, TAPI_DEVTOOL_TIMEOUT_MS, &app);
    (void)tapi_cc_destroy(app);
    return rc;
}

te_errno
tsapi_build_link_consumer(tapi_job_factory_t *factory,
                          const char *consumer_src, const char *out)
{
    /* The consumer #includes client.c, so client.c is not a separate
     * source: the static parse entry is callable in the consumer's own
     * unit. gc-sections keeps only the parse entry and drops the rest. */
    const char *sources[] = { consumer_src };
    const char *includes[] = { TSAPI_UHTTPD_INC, TSAPI_LIBUBOX_INC };
    const char *defines[] = { "_GNU_SOURCE" };
    const char *cflags[] = { "-ffunction-sections", "-fdata-sections" };
    const char *ldflags[] = { "-Wl,--gc-sections" };
    tapi_cc_opt  opt = tapi_cc_default_opt;
    tapi_cc_app *app = NULL;
    te_errno     rc;

    opt.sources = sources;
    opt.n_sources = TE_ARRAY_LEN(sources);
    opt.include_dirs = includes;
    opt.n_include_dirs = TE_ARRAY_LEN(includes);
    opt.defines = defines;
    opt.n_defines = TE_ARRAY_LEN(defines);
    opt.cflags = cflags;
    opt.n_cflags = TE_ARRAY_LEN(cflags);
    opt.ldflags = ldflags;
    opt.n_ldflags = TE_ARRAY_LEN(ldflags);
    opt.std = TSAPI_C_STD;
    opt.output = out;
    opt.workdir = TSAPI_BUILD_OUT;

    rc = tapi_cc_do(factory, &opt, TAPI_DEVTOOL_TIMEOUT_MS, &app);
    (void)tapi_cc_destroy(app);
    return rc;
}

te_errno
tsapi_build_asan_target(tapi_job_factory_t *factory, const char *harness_src,
                        const char *cov_allowlist, const char *out)
{
    /* The harness #includes client.c, so only the harness is a source. */
    const char *sources[] = { harness_src };
    const char *includes[] = { TSAPI_UHTTPD_INC, TSAPI_LIBUBOX_INC };
    const char *defines[] = { "_GNU_SOURCE" };
    /*
     * Coverage is restricted to the parse entry (the allowlist cflag).
     * Without it the coverage PC-table holds a pointer to every function in
     * client.c, which roots the daemon functions so -Wl,--gc-sections
     * cannot drop them and their callees (ustream, uloop, uh_handle_request,
     * the tls path) fail the link. See decision D10 and
     * parse-safety/cov-allowlist.txt.
     *
     * -fsanitize-address-globals-dead-stripping is the second half of the
     * isolation under ASan. client.c holds a static read-callback dispatch
     * table (read_cbs[]) that points at client_header_cb and the other read
     * callbacks. AddressSanitizer instruments and registers every global,
     * and on a toolchain where ASan global dead-stripping is off (the Linux
     * default) that registration roots read_cbs, which roots the whole read
     * callback graph, which gc-sections then cannot drop, so its daemon
     * callees fail the link. This flag makes ASan register globals in the
     * dead-strip-compatible form, so gc-sections drops the unreferenced
     * read_cbs and the whole kept graph with it. The harness also ships
     * link-only stubs for that graph's callees as a portable fallback.
     */
    te_string    allow_flag = TE_STRING_INIT;
    const char  *cflags[6];
    const char  *ldflags[] = { "-Wl,--gc-sections" };
    tapi_cc_opt  opt = tapi_cc_default_opt;
    tapi_cc_app *app = NULL;
    te_errno     rc;

    te_string_append(&allow_flag, "-fsanitize-coverage-allowlist=%s",
                     cov_allowlist);
    cflags[0] = "-fsanitize=fuzzer,address";
    cflags[1] = "-fno-omit-frame-pointer";
    cflags[2] = "-ffunction-sections";
    cflags[3] = "-fdata-sections";
    cflags[4] = "-fsanitize-address-globals-dead-stripping";
    cflags[5] = allow_flag.ptr;

    opt.sources = sources;
    opt.n_sources = TE_ARRAY_LEN(sources);
    opt.include_dirs = includes;
    opt.n_include_dirs = TE_ARRAY_LEN(includes);
    opt.defines = defines;
    opt.n_defines = TE_ARRAY_LEN(defines);
    opt.cflags = cflags;
    opt.n_cflags = TE_ARRAY_LEN(cflags);
    opt.ldflags = ldflags;
    opt.n_ldflags = TE_ARRAY_LEN(ldflags);
    opt.compiler = "clang";      /* -fsanitize=fuzzer is a clang feature */
    opt.std = TSAPI_C_STD;
    opt.debug = true;
    opt.opt_level = "1";
    opt.output = out;
    opt.workdir = TSAPI_BUILD_OUT;

    rc = tapi_cc_do(factory, &opt, TAPI_DEVTOOL_TIMEOUT_MS, &app);
    (void)tapi_cc_destroy(app);
    te_string_free(&allow_flag);
    return rc;
}
