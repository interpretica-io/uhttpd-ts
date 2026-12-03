/** @file
 * @brief Shared build area, source fetch and patch (decisions D1, D10)
 *
 * The deployment and parse-safety groups both build the pinned uhttpd HTTP
 * request parser on the IUT agent (localhost, D6). The pin, the build
 * paths, the source fetch and the QSDK patch application are defined once
 * here so the two groups cannot drift apart. The fetch and the patch run
 * one program per step through tapi_job with an argv array and no shell;
 * that is deployment provisioning, which the hard rule exempts.
 *
 * The parse entry is client_parse_request in client.c, the HTTP
 * request-line parser. It is isolated with function sections and dead-code
 * strip (decision D10): the whole real client.c translation unit is
 * compiled, and the linker keeps only client_parse_request (with its
 * same-unit helper find_idx and the method and version tables) and drops
 * every other function. The unit is built without -DHAVE_UBUS, -DHAVE_TLS
 * and -DHAVE_UCODE, so uhttpd.h pulls in only the libubox headers, no
 * libubus, no json-c, no ucode. client_parse_request's one cross-unit
 * reference is blobmsg_add_field (blobmsg_add_string is static inline in
 * blobmsg.h and inlines to it); the harness and the consumer each provide
 * a stub for that single libubox symbol, so no libubox object is built or
 * linked (decision D10, like umdns-ts). libubox is fetched for its headers
 * only; it is never built (its cmake hard-requires json-c).
 *
 * Copyright (C) 2026 Interpretica Unipessoal Lda
 *
 * @author Aleksandr Terentev <aleksandr.terentev@interpretica.io>
 */

#ifndef __TSAPI_BUILD_H__
#define __TSAPI_BUILD_H__

#include "te_errno.h"
#include "tapi_job.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Shared build area on the IUT agent. */
#define TSAPI_BUILD_ROOT    "/tmp/uhttpd-ts-build"
#define TSAPI_BUILD_SRC     TSAPI_BUILD_ROOT "/src"
#define TSAPI_BUILD_OUT     TSAPI_BUILD_ROOT "/build"
/* uhttpd is cloned here; libubox next to it so that an include path of
 * TSAPI_BUILD_SRC resolves client.c's <libubox/...> includes. */
#define TSAPI_UHTTPD_SRC    TSAPI_BUILD_SRC "/uhttpd"
#define TSAPI_LIBUBOX_SRC   TSAPI_BUILD_SRC "/libubox"

/* Pins (docs/inputs.md, README.md). uhttpd upstream commit (PKG_RELEASE 5)
 * that QSDK win_qsdk.common.1.0.r50 pins, plus the ten QSDK patches
 * vendored under dut/qsdk-r50/patches and applied to this tree. libubox is
 * pinned at the commit QSDK pins; only its headers are used. A git checkout
 * verifies the commit, so no output is parsed. */
#define TSAPI_UHTTPD_URL    "https://git.openwrt.org/project/uhttpd.git"
#define TSAPI_UHTTPD_SHA    "7e64e8bad2415cec0a6d9770ec379db54273c7a7"
#define TSAPI_LIBUBOX_URL   "https://git.openwrt.org/project/libubox.git"
#define TSAPI_LIBUBOX_SHA   "49056d178f42da98048a5d4c23f83a6f6bc6dd80"

/* The parse translation unit and the include directories it compiles with.
 * TSAPI_UHTTPD_SRC resolves client.c, uhttpd.h, utils.h and tls.h;
 * TSAPI_BUILD_SRC resolves <libubox/...> (libubox is its subdirectory). */
#define TSAPI_PARSE_TU      TSAPI_UHTTPD_SRC "/client.c"
#define TSAPI_UHTTPD_INC    TSAPI_UHTTPD_SRC
#define TSAPI_LIBUBOX_INC   TSAPI_BUILD_SRC
/* One libubox header the deployment manifest checks is present. */
#define TSAPI_LIBUBOX_HDR   TSAPI_LIBUBOX_SRC "/blobmsg.h"
/* The compiled parse-unit object, the deployment build artifact. */
#define TSAPI_PARSE_OBJ     TSAPI_BUILD_OUT "/client.o"
/* A stamp that records the QSDK patches were applied to the source. */
#define TSAPI_PATCH_STAMP   TSAPI_UHTTPD_SRC "/.qsdk-patched"

/* The AddressSanitizer + libFuzzer target built from the harness (which
 * includes client.c). The parse-safety and known-bugs groups drive it. */
#define TSAPI_ASAN_TARGET   TSAPI_BUILD_OUT "/fuzz_http"
/* The harness source, relative to TS_TOPDIR (the suite source root). It
 * #includes client.c, so client.c is not listed as a separate source. */
#define TSAPI_FUZZ_HARNESS_REL  "uhttpd-ts/parse-safety/fuzz_http.c"
/* The SanitizerCoverage allowlist, relative to TS_TOPDIR. It restricts
 * coverage to the parse entry, so the PC-table does not root the rest of
 * client.c and gc-sections can drop it (decision D10). */
#define TSAPI_COV_ALLOWLIST_REL "uhttpd-ts/parse-safety/cov-allowlist.txt"

/**
 * Run one program with an argv array on the agent.
 *
 * @param[in]  factory  Job factory.
 * @param[in]  argv     NULL-terminated argv; argv[0] is the program.
 * @param[out] code     Exit code, or -1 if the program did not exit
 *                      normally (may be NULL).
 *
 * @return Status code of running the job, not of the program.
 */
extern te_errno tsapi_build_run_prog(tapi_job_factory_t *factory,
                                     const char **argv, int *code);

/**
 * Create the shared build area on the agent.
 *
 * @param factory       Job factory.
 *
 * @return Status code. TE_ESHCMD when mkdir failed.
 */
extern te_errno tsapi_build_mkdirs(tapi_job_factory_t *factory);

/**
 * Clone a repository (idempotent) and check out a commit.
 *
 * @param factory       Job factory.
 * @param url           Repository URL.
 * @param dir           Destination directory on the agent.
 * @param sha           Commit to check out.
 *
 * @return Status code. TE_ESHCMD when the fetch or checkout failed.
 */
extern te_errno tsapi_build_fetch(tapi_job_factory_t *factory,
                                  const char *url, const char *dir,
                                  const char *sha);

/**
 * Apply the vendored QSDK patches to the fetched uhttpd source.
 *
 * Idempotent: a stamp file records that the patches were applied, so a
 * re-run on a reused build area does not apply them twice. The patches
 * live under @c <topdir>/dut/qsdk-r50/patches.
 *
 * @param factory       Job factory.
 * @param topdir        Suite source root (TS_TOPDIR on the agent).
 *
 * @return Status code. TE_ESHCMD when a patch failed to apply.
 */
extern te_errno tsapi_build_apply_patches(tapi_job_factory_t *factory,
                                          const char *topdir);

/**
 * Fetch the pinned sources, create the build area, and apply the patches.
 *
 * Clones uhttpd and libubox (libubox for its headers only, never built),
 * creates the build area, and applies the QSDK patches to uhttpd. A
 * convenience over the individual steps, since every build group does
 * exactly this first.
 *
 * @param factory       Job factory.
 * @param topdir        Suite source root (TS_TOPDIR on the agent).
 *
 * @return Status code.
 */
extern te_errno tsapi_build_prepare(tapi_job_factory_t *factory,
                                    const char *topdir);

/**
 * Compile the parse translation unit into an object (decision D10).
 *
 * Compiles client.c with @c -ffunction-sections @c -fdata-sections into
 * @c TSAPI_PARSE_OBJ, against the uhttpd and libubox headers and without
 * @c -DHAVE_UBUS. This is the deployment build artifact and proves the
 * patched parse unit compiles at the pin.
 *
 * @param factory       Job factory.
 *
 * @return Status code. TE_ESHCMD when the compile failed.
 */
extern te_errno tsapi_build_parse_object(tapi_job_factory_t *factory);

/**
 * Compile and link a consumer that includes client.c, with dead-code strip.
 *
 * client_parse_request is static in client.c, so the consumer @c \#includes
 * client.c and calls it in the same unit. The consumer provides the one
 * blobmsg_add_field stub. The link uses @c -Wl,--gc-sections, so only
 * client_parse_request (and its same-unit helpers) is kept and the rest of
 * client.c, with its references to the daemon and to libubox, is dropped.
 *
 * @param factory       Job factory.
 * @param consumer_src  Absolute path of the consumer source on the agent.
 * @param out           Output path of the consumer on the agent.
 *
 * @return Status code. TE_ESHCMD when the build or link failed.
 */
extern te_errno tsapi_build_link_consumer(tapi_job_factory_t *factory,
                                          const char *consumer_src,
                                          const char *out);

/**
 * Build the AddressSanitizer + libFuzzer target (decision D10).
 *
 * Compiles @p harness_src (which @c \#includes client.c) under
 * @c -fsanitize=fuzzer,address with clang, with function sections and
 * @c -Wl,--gc-sections, into @p out. Coverage is restricted to the parse
 * entry with @c -fsanitize-coverage-allowlist=@p cov_allowlist, so the
 * coverage PC-table does not root the rest of client.c and gc-sections
 * drops it (decision D10). The source must already be fetched and patched
 * (tsapi_build_prepare()).
 *
 * @param factory        Job factory.
 * @param harness_src    Absolute path of the libFuzzer harness on the agent.
 * @param cov_allowlist  Absolute path of the coverage allowlist on the agent.
 * @param out            Output path of the target on the agent.
 *
 * @return Status code. TE_ESHCMD when the build failed.
 */
extern te_errno tsapi_build_asan_target(tapi_job_factory_t *factory,
                                        const char *harness_src,
                                        const char *cov_allowlist,
                                        const char *out);

#ifdef __cplusplus
} /* extern "C" */
#endif
#endif /* !__TSAPI_BUILD_H__ */
