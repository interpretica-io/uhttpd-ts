/** @file
 * @brief uhttpd-ts shared helpers
 *
 * Engine-side helpers shared by every uhttpd-ts group.  A test is a pure TE
 * orchestrator: it drives the real uhttpd (and the private ubusd its bridge
 * needs) on a Test Agent through @ref tapi_job, reads back exit status and
 * captured output, asserts, and turns the numbers into native TE MI
 * line-graphs.  The wire traffic is crafted either with @ref tapi_tad (the
 * functional HTTP group) or with the staged @c uhttpd_dos client (the security
 * group); the test itself only drives.
 *
 * The agent runs as root (ubusd denies PUBLISH to a non-root client), via the
 * rcfunix @c sudo option in conf/rcf.conf.
 *
 * Copyright (C) 2025-2026 Interpretica Unipessoal Lda
 * @author Maxim Menshikov <maxim.menshikov@interpretica.io>
 */

#ifndef __UHTTPD_TS_H__
#define __UHTTPD_TS_H__

#include "te_defs.h"
#include "te_errno.h"
#include "te_string.h"
#include "te_mi_log.h"
#include "rcf_rpc.h"
#include "tapi_job.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Per-test context: the agent, its RPC server and job factory. */
typedef struct uhttpd_ts_ctx {
    char                 ta[RCF_MAX_NAME];  /**< resolved Test Agent name    */
    rcf_rpc_server      *rpcs;              /**< RPC server on the agent     */
    tapi_job_factory_t  *factory;           /**< job factory over @c rpcs    */
    char                 build[256];        /**< tool build dir on the agent */
    char                 host[64];          /**< loopback address to drive   */
} uhttpd_ts_ctx;

/**
 * Resolve the (single localhost) Test Agent, create an RPC server and a job
 * factory on it, and record the tool build directory.  Call once per test.
 */
extern te_errno uhttpd_ts_ctx_init(uhttpd_ts_ctx *ctx);

/** Release the RPC server and job factory. */
extern void uhttpd_ts_ctx_fini(uhttpd_ts_ctx *ctx);

/**
 * Build the uhttpd tool tree (tools/build.sh) on the agent via tapi_job:
 * the real uhttpd vuln+fixed, the ubus bridge plugin, the uhttpd_dos client,
 * and a staged ubusd with its libraries.  Idempotent.  Called from the suite
 * prologue.
 */
extern te_errno uhttpd_ts_build_tools(uhttpd_ts_ctx *ctx);

/**
 * Run a program on the agent to completion.
 *
 * @param ctx         context
 * @param argv        NULL-terminated argv (argv[0] is the program path)
 * @param env         NULL-terminated environment, or NULL
 * @param timeout_ms  wait timeout (< 0 => a generous default)
 * @param exit_code   filled with the exit code (-1 if signalled/unknown)
 * @param output      combined stdout+stderr, appended (caller inits/frees)
 */
extern te_errno uhttpd_ts_run_wait(uhttpd_ts_ctx *ctx, const char *const argv[],
                                   const char *const env[], int timeout_ms,
                                   int *exit_code, te_string *output);

/** Start a long-running program on the agent and leave it running. */
extern te_errno uhttpd_ts_job_spawn(uhttpd_ts_ctx *ctx, const char *const argv[],
                                    const char *const env[], tapi_job_t **job);

/** Kill and destroy a spawned job (NULL-safe). */
extern void uhttpd_ts_job_kill(tapi_job_t *job);

/** Non-blocking check whether a spawned job has terminated (crash/exit).
 * Returns TRUE if it is gone and fills exit_code (128+signo on a signal). */
extern te_bool uhttpd_ts_job_exited(tapi_job_t *job, int timeout_ms,
                                    int *exit_code);

/**
 * Start a private ubusd and the selected uhttpd @p variant ("vuln"/"fixed") as
 * held jobs, serving on @p port with the given slot cap and network timeout,
 * with the ubus bridge mounted at /ubus (-a, noauth).  Waits until uhttpd
 * answers a GET.  Stop both with uhttpd_ts_job_kill().
 */
extern te_errno uhttpd_ts_server_start(uhttpd_ts_ctx *ctx, const char *variant,
                                       int port, int max_conn, int net_timeout,
                                       tapi_job_t **ubusd, tapi_job_t **uhttpd);

/**
 * Issue @p count ordinary GET / requests through the staged uhttpd_dos client
 * and return how many returned 200 (the availability measurement).
 */
extern int uhttpd_ts_probe(uhttpd_ts_ctx *ctx, int port, int count);

/**
 * Issue one @p method request for @p path through uhttpd_dos and return the
 * HTTP status code; if @p bytes is not NULL, store the reply size.
 */
extern int uhttpd_ts_req(uhttpd_ts_ctx *ctx, int port, const char *method,
                         const char *path, int *bytes);

/** Path of the uhttpd_dos client on the agent, into @p buf. */
extern void uhttpd_ts_dos_bin(const uhttpd_ts_ctx *ctx, char *buf, size_t size);

/** Build the LD_LIBRARY_PATH=<build> environment vector (env[0..1]). */
extern void uhttpd_ts_env(const uhttpd_ts_ctx *ctx, char *buf, size_t size,
                          const char *env[2]);

/**
 * Emit a single-point MI line-graph for one value, using the measurement's
 * sequence number as the X axis (TE_MI_GRAPH_AUTO_SEQNO).
 */
extern void uhttpd_ts_chart_point(const char *tool, te_mi_meas_type type,
                                  const char *name, const char *title,
                                  double value,
                                  te_mi_meas_multiplier multiplier);

#ifdef __cplusplus
}
#endif

#endif /* __UHTTPD_TS_H__ */
