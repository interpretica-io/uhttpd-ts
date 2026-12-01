/** @file
 * @brief uhttpd-ts memory-safety harness runner
 *
 * Thin TE wrapper that runs the suite-level mem-audit harness
 * (mem-audit/run.sh) for a DUT variant on a Test Agent and hands back its
 * key=value stdout. The harness compiles the real per-variant utils.c with
 * AddressSanitizer and calls uh_urldecode / uh_b64decode with OOB-driving
 * inputs; the QSDK build stays clean, the unpatched control trips.
 *
 * Copyright (C) 2026 Interpretica Unipessoal Lda
 *
 * @author Aleksandr Terentev <aleksandr.terentev@interpretica.io>
 */

#ifndef __UHTTPD_TS_MEM_H__
#define __UHTTPD_TS_MEM_H__

#include "te_errno.h"
#include "te_string.h"

/** Append the name of the first Test Agent to @p ta (TE_ENOENT if none). */
extern te_errno uhttpd_mem_first_ta(te_string *ta);

/**
 * Run a suite-level shell runner on agent @p ta and collect its key=value
 * stdout. Runs @c ${TS_TOPDIR}/<script> <arg> via tapi_job.
 *
 * @param[in]  ta          Test Agent name.
 * @param[in]  script      Runner path relative to TS_TOPDIR (e.g.
 *                         "mem-audit/run.sh", "ubus-audit/run.sh").
 * @param[in]  arg         Single argument passed to the runner.
 * @param[in]  timeout_ms  Per-receive / wait budget.
 * @param[out] out         stdout accumulated as key=value lines (newline-kept).
 * @param[out] exit_code   runner exit code, or -1 if not exited cleanly.
 */
extern te_errno uhttpd_run(const char *ta, const char *script, const char *arg,
                           int timeout_ms, te_string *out, int *exit_code);

/** Back-compat wrapper: uhttpd_run(ta, "mem-audit/run.sh", variant, ...). */
extern te_errno uhttpd_mem_run(const char *ta, const char *variant,
                               int timeout_ms, te_string *out, int *exit_code);

#endif /* __UHTTPD_TS_MEM_H__ */
