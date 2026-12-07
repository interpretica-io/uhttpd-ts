/** @file
 * @brief uhttpd-ts shared helpers (tapi_job based)
 *
 * Copyright (C) 2025-2026 Interpretica Unipessoal Lda
 * @author Maxim Menshikov <maxim.menshikov@interpretica.io>
 */

#include "te_config.h"

#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "uhttpd_ts.h"
#include "te_str.h"
#include "te_string.h"
#include "logger_api.h"
#include "rcf_api.h"
#include "tapi_job.h"
#include "tapi_job_factory_rpc.h"

#define UHTTPD_TS_DEFAULT_TIMEOUT_MS 60000

static const char *
build_dir(void)
{
    const char *b = getenv("UHTTPD_TS_BUILD");
    static char def[256];

    if (b != NULL && b[0] != '\0')
        return b;
    TE_SPRINTF(def, "%s/aob/uhttpd-ts-build", getenv("HOME") ?: "/root");
    return def;
}

te_errno
uhttpd_ts_ctx_init(uhttpd_ts_ctx *ctx)
{
    char     list[256] = "";
    size_t   len = sizeof(list);
    te_errno rc;

    memset(ctx, 0, sizeof(*ctx));

    rc = rcf_get_ta_list(list, &len);
    if (rc != 0)
    {
        ERROR("rcf_get_ta_list() failed: %r", rc);
        return rc;
    }
    if (list[0] == '\0')
    {
        ERROR("no Test Agent is configured (conf/rcf.conf)");
        return TE_RC(TE_TAPI, TE_ENOENT);
    }
    te_strlcpy(ctx->ta, list, sizeof(ctx->ta));

    rc = rcf_rpc_server_get(ctx->ta, "uhttpd_rpcs", NULL,
                            RCF_RPC_SERVER_GET_REUSE, &ctx->rpcs);
    if (rc != 0)
    {
        ERROR("rcf_rpc_server_get(%s) failed: %r", ctx->ta, rc);
        return rc;
    }

    rc = tapi_job_factory_rpc_create(ctx->rpcs, &ctx->factory);
    if (rc != 0)
    {
        ERROR("tapi_job_factory_rpc_create() failed: %r", rc);
        return rc;
    }

    te_strlcpy(ctx->build, build_dir(), sizeof(ctx->build));
    te_strlcpy(ctx->host, getenv("UHTTPD_TS_HOST") ?: "127.0.0.1",
               sizeof(ctx->host));

    RING("uhttpd-ts: agent=%s build=%s host=%s", ctx->ta, ctx->build,
         ctx->host);
    return 0;
}

void
uhttpd_ts_ctx_fini(uhttpd_ts_ctx *ctx)
{
    if (ctx->factory != NULL)
    {
        tapi_job_factory_destroy(ctx->factory);
        ctx->factory = NULL;
    }
}

void
uhttpd_ts_env(const uhttpd_ts_ctx *ctx, char *buf, size_t size,
              const char *env[2])
{
    te_snprintf(buf, size, "LD_LIBRARY_PATH=%s", ctx->build);
    env[0] = buf;
    env[1] = NULL;
}

void
uhttpd_ts_dos_bin(const uhttpd_ts_ctx *ctx, char *buf, size_t size)
{
    te_snprintf(buf, size, "%s/uhttpd_dos", ctx->build);
}

static void
drain_filter(tapi_job_channel_t *filter, te_string *output)
{
    tapi_job_buffer_t buf = TAPI_JOB_BUFFER_INIT;

    while (true)
    {
        te_errno rc = tapi_job_receive(TAPI_JOB_CHANNEL_SET(filter), 1000,
                                       &buf);

        if (rc != 0)
            break;
        if (buf.data.len > 0)
            te_string_append(output, "%s\n", buf.data.ptr);
        te_string_reset(&buf.data);
    }
    te_string_free(&buf.data);
}

te_errno
uhttpd_ts_run_wait(uhttpd_ts_ctx *ctx, const char *const argv[],
                   const char *const env[], int timeout_ms, int *exit_code,
                   te_string *output)
{
    tapi_job_t         *job = NULL;
    tapi_job_channel_t *filter = NULL;
    tapi_job_channel_t *out_chan = NULL;
    tapi_job_channel_t *err_chan = NULL;
    tapi_job_status_t   status;
    te_errno            rc;

    if (timeout_ms < 0)
        timeout_ms = UHTTPD_TS_DEFAULT_TIMEOUT_MS;

    rc = tapi_job_simple_create(ctx->factory, &(tapi_job_simple_desc_t){
            .program    = argv[0],
            .argv       = (const char **)argv,
            .env        = (const char **)env,
            .job_loc    = &job,
            .stdout_loc = &out_chan,
            .stderr_loc = &err_chan,
            .filters = TAPI_JOB_SIMPLE_FILTERS(
                {.use_stdout = true, .use_stderr = true, .readable = true,
                 .log_level = TE_LL_RING, .re = ".*", .extract = 0,
                 .filter_var = &filter}),
        });
    if (rc != 0)
    {
        ERROR("tapi_job_simple_create(%s) failed: %r", argv[0], rc);
        return rc;
    }

    rc = tapi_job_start(job);
    if (rc != 0)
    {
        ERROR("tapi_job_start(%s) failed: %r", argv[0], rc);
        tapi_job_destroy(job, -1);
        return rc;
    }

    rc = tapi_job_wait(job, timeout_ms, &status);
    if (rc != 0)
    {
        ERROR("tapi_job_wait(%s) failed: %r", argv[0], rc);
        tapi_job_destroy(job, -1);
        return rc;
    }

    if (output != NULL)
        drain_filter(filter, output);

    if (exit_code != NULL)
        *exit_code = (status.type == TAPI_JOB_STATUS_EXITED)
                     ? status.value : -1;

    tapi_job_destroy(job, -1);
    return 0;
}

te_errno
uhttpd_ts_job_spawn(uhttpd_ts_ctx *ctx, const char *const argv[],
                    const char *const env[], tapi_job_t **job)
{
    tapi_job_channel_t *out_chan = NULL;
    tapi_job_channel_t *err_chan = NULL;
    te_errno rc;

    *job = NULL;
    rc = tapi_job_simple_create(ctx->factory, &(tapi_job_simple_desc_t){
            .program    = argv[0],
            .argv       = (const char **)argv,
            .env        = (const char **)env,
            .job_loc    = job,
            .stdout_loc = &out_chan,
            .stderr_loc = &err_chan,
            .filters = TAPI_JOB_SIMPLE_FILTERS(
                {.use_stdout = true, .use_stderr = true, .readable = false,
                 .log_level = TE_LL_RING}),
        });
    if (rc != 0)
    {
        ERROR("tapi_job_simple_create(%s) failed: %r", argv[0], rc);
        return rc;
    }

    rc = tapi_job_start(*job);
    if (rc != 0)
    {
        ERROR("tapi_job_start(%s) failed: %r", argv[0], rc);
        tapi_job_destroy(*job, -1);
        *job = NULL;
        return rc;
    }
    return 0;
}

void
uhttpd_ts_job_kill(tapi_job_t *job)
{
    if (job != NULL)
        tapi_job_destroy(job, 1000);
}

te_bool
uhttpd_ts_job_exited(tapi_job_t *job, int timeout_ms, int *exit_code)
{
    tapi_job_status_t status;
    te_errno          rc;

    if (job == NULL)
        return FALSE;

    rc = tapi_job_wait(job, timeout_ms, &status);
    if (rc == TE_RC(TE_TAPI, TE_EINPROGRESS) ||
        rc == TE_RC(TE_TAPI, TE_ETIMEDOUT))
        return FALSE;
    if (rc != 0)
        return FALSE;

    if (exit_code != NULL)
        *exit_code = (status.type == TAPI_JOB_STATUS_EXITED)
                     ? status.value : 128 + status.value;
    return TRUE;
}

/* Run "uhttpd_dos <host> <port> probe <count>" and return the served count. */
int
uhttpd_ts_probe(uhttpd_ts_ctx *ctx, int port, int count)
{
    char        dos[320];
    char        sport[16];
    char        scount[16];
    const char *argv[6];
    const char *env[2];
    char        ld[320];
    te_string   out = TE_STRING_INIT;
    int         code = -1;
    int         served = 0;
    char       *p;

    uhttpd_ts_dos_bin(ctx, dos, sizeof(dos));
    uhttpd_ts_env(ctx, ld, sizeof(ld), env);
    TE_SPRINTF(sport, "%d", port);
    TE_SPRINTF(scount, "%d", count);
    argv[0] = dos; argv[1] = ctx->host; argv[2] = sport;
    argv[3] = "probe"; argv[4] = scount; argv[5] = NULL;

    if (uhttpd_ts_run_wait(ctx, argv, env, 20000, &code, &out) == 0 &&
        out.ptr != NULL && (p = strstr(out.ptr, "SERVED ")) != NULL)
        served = atoi(p + strlen("SERVED "));

    te_string_free(&out);
    return served;
}

int
uhttpd_ts_req(uhttpd_ts_ctx *ctx, int port, const char *method,
              const char *path, int *bytes)
{
    char        dos[320];
    char        sport[16];
    const char *argv[7];
    const char *env[2];
    char        ld[320];
    te_string   out = TE_STRING_INIT;
    int         code = -1;
    int         status = 0;
    char       *p;

    uhttpd_ts_dos_bin(ctx, dos, sizeof(dos));
    uhttpd_ts_env(ctx, ld, sizeof(ld), env);
    TE_SPRINTF(sport, "%d", port);
    argv[0] = dos; argv[1] = ctx->host; argv[2] = sport;
    argv[3] = "req"; argv[4] = method; argv[5] = path; argv[6] = NULL;

    if (uhttpd_ts_run_wait(ctx, argv, env, 20000, &code, &out) == 0 &&
        out.ptr != NULL)
    {
        if ((p = strstr(out.ptr, "STATUS ")) != NULL)
            status = atoi(p + strlen("STATUS "));
        if (bytes != NULL && (p = strstr(out.ptr, "BYTES ")) != NULL)
            *bytes = atoi(p + strlen("BYTES "));
    }
    te_string_free(&out);
    return status;
}

te_errno
uhttpd_ts_server_start(uhttpd_ts_ctx *ctx, const char *variant, int port,
                       int max_conn, int net_timeout, tapi_job_t **ubusd,
                       tapi_job_t **uhttpd)
{
    char         sock[128];
    char         docroot[320];
    char         ubusd_bin[320];
    char         uhttpd_bin[320];
    char         ld[320];
    const char  *env[2];
    char         sport[16], snet[16], snconn[16];
    te_errno     rc;
    int          i;

    *ubusd = NULL;
    *uhttpd = NULL;

    TE_SPRINTF(sock, "/tmp/uhttpd-ts-%s-%d.sock", variant, (int)getpid());
    TE_SPRINTF(docroot, "%s/www", ctx->build);
    TE_SPRINTF(ubusd_bin, "%s/ubusd", ctx->build);
    TE_SPRINTF(uhttpd_bin, "%s/uhttpd-%s", ctx->build, variant);
    TE_SPRINTF(sport, "%d:%d", 0, port);   /* placeholder, replaced below */
    uhttpd_ts_env(ctx, ld, sizeof(ld), env);

    /* fresh socket */
    {
        const char *rm[] = { "/bin/sh", "-c", NULL, NULL };
        char        cmd[256];
        int         code = -1;

        TE_SPRINTF(cmd, "rm -f '%s'", sock);
        rm[2] = cmd;
        uhttpd_ts_run_wait(ctx, rm, NULL, 5000, &code, NULL);
    }

    TE_SPRINTF(sport, "%s:%d", ctx->host, port);
    TE_SPRINTF(snet, "%d", net_timeout);
    TE_SPRINTF(snconn, "%d", max_conn);

    {
        const char *a[] = { ubusd_bin, "-s", sock, NULL };
        rc = uhttpd_ts_job_spawn(ctx, a, env, ubusd);
        if (rc != 0)
            return rc;
    }
    usleep(500000);

    {
        const char *a[] = {
            uhttpd_bin, "-f", "-p", sport, "-h", docroot,
            "-u", "/ubus", "-U", sock, "-a",
            "-t", "5", "-T", snet, "-k", "0", "-N", snconn, NULL
        };
        rc = uhttpd_ts_job_spawn(ctx, a, env, uhttpd);
        if (rc != 0)
        {
            uhttpd_ts_job_kill(*ubusd);
            *ubusd = NULL;
            return rc;
        }
    }

    /* readiness: uhttpd answers a GET */
    for (i = 0; i < 30; i++)
    {
        usleep(100000);
        if (uhttpd_ts_probe(ctx, port, 1) == 1)
            return 0;
    }

    ERROR("uhttpd (%s) did not become ready on %s:%d", variant, ctx->host,
          port);
    uhttpd_ts_job_kill(*uhttpd);
    uhttpd_ts_job_kill(*ubusd);
    *uhttpd = NULL;
    *ubusd = NULL;
    return TE_RC(TE_TAPI, TE_ETIMEDOUT);
}

te_errno
uhttpd_ts_build_tools(uhttpd_ts_ctx *ctx)
{
    const char *src   = getenv("UHTTPD_TS_TOOLS");
    const char *tesrc = getenv("TE_TS_SRC");
    char        buildsh[512];
    te_string   out = TE_STRING_INIT;
    int         code = -1;
    te_errno    rc;

    if (src != NULL && src[0] != '\0')
        te_snprintf(buildsh, sizeof(buildsh), "%s/build.sh", src);
    else if (tesrc != NULL && tesrc[0] != '\0')
        te_snprintf(buildsh, sizeof(buildsh), "%s/tools/build.sh", tesrc);
    else
        te_strlcpy(buildsh, "tools/build.sh", sizeof(buildsh));

    {
        const char *argv[] = { "/bin/bash", buildsh, NULL };
        char        e_work[320], e_path[1024], e_home[256];
        char        e_src[320], e_fix[320], e_ubus[320];
        const char *env[8];
        size_t      n = 0;

        te_snprintf(e_work, sizeof(e_work), "WORK=%s", ctx->build);
        te_snprintf(e_path, sizeof(e_path), "PATH=%s",
                    getenv("PATH") ?: "/usr/local/bin:/usr/bin:/bin");
        te_snprintf(e_home, sizeof(e_home), "HOME=%s",
                    getenv("HOME") ?: "/root");
        env[n++] = e_work;
        env[n++] = e_path;
        env[n++] = e_home;
        if (getenv("UHTTPD_SRC") != NULL)
        {
            te_snprintf(e_src, sizeof(e_src), "UHTTPD_SRC=%s",
                        getenv("UHTTPD_SRC"));
            env[n++] = e_src;
        }
        if (getenv("UHTTPD_FIX_REF") != NULL)
        {
            te_snprintf(e_fix, sizeof(e_fix), "UHTTPD_FIX_REF=%s",
                        getenv("UHTTPD_FIX_REF"));
            env[n++] = e_fix;
        }
        if (getenv("UBUS_BUILD") != NULL)
        {
            te_snprintf(e_ubus, sizeof(e_ubus), "UBUS_BUILD=%s",
                        getenv("UBUS_BUILD"));
            env[n++] = e_ubus;
        }
        env[n] = NULL;

        RING("uhttpd-ts: building tools via %s", buildsh);
        rc = uhttpd_ts_run_wait(ctx, argv, env, 600000, &code, &out);
    }

    if (rc == 0 && code != 0)
    {
        ERROR("tools/build.sh exited with code %d", code);
        rc = TE_RC(TE_TAPI, TE_EFAIL);
    }
    te_string_free(&out);
    return rc;
}

void
uhttpd_ts_chart_point(const char *tool, te_mi_meas_type type, const char *name,
                      const char *title, double value,
                      te_mi_meas_multiplier multiplier)
{
    te_mi_logger *logger = NULL;

    if (te_mi_logger_meas_create(tool, &logger) != 0 || logger == NULL)
        return;

    te_mi_logger_add_meas(logger, NULL, type, name, TE_MI_MEAS_AGGR_SINGLE,
                          value, multiplier);
    te_mi_logger_add_meas_view(logger, NULL, TE_MI_MEAS_VIEW_LINE_GRAPH,
                               name, title);
    te_mi_logger_meas_graph_axis_add_name(logger, NULL,
                               TE_MI_MEAS_VIEW_LINE_GRAPH, name,
                               TE_MI_GRAPH_AXIS_X, TE_MI_GRAPH_AUTO_SEQNO);
    te_mi_logger_meas_graph_axis_add(logger, NULL,
                               TE_MI_MEAS_VIEW_LINE_GRAPH, name,
                               TE_MI_GRAPH_AXIS_Y, type, name);
    te_mi_logger_destroy(logger);
}
