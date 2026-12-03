/** @file
 * @brief Parse-safety: deterministic boundary and negative inputs
 *
 * Replays crafted HTTP request lines against the AddressSanitizer target
 * one at a time. A libFuzzer binary given a file argument runs that one
 * input and exits: 0 when the parser handled it, non-zero when ASan or a
 * crash fired. These are the resilience cases the request-line parser must
 * survive on the pinned, patched revision: a line with no path or no
 * version, an unknown method or version, collapsed and trailing spaces, a
 * very long URL, and non-printable bytes (REQ-ROB-1, REQ-ROB-2, REQ-RES-1).
 * The valid and root-URL lines prove the parse path (REQ-PARSE-1).
 *
 * The crafted line is written to the agent with tapi_file_create_by_spec_ta
 * as one length-bounded literal chunk, which is binary safe. The target is
 * run as one program with an argv array; no shell, no parsed output
 * (decision D3). The crafted input is generated at run time and never
 * committed (decision D5). The harness copies the file bytes into a
 * NUL-terminated buffer before calling the parser, exactly as the server
 * hands it a NUL-terminated request line.
 *
 * Copyright (C) 2026 Interpretica Unipessoal Lda
 *
 * @author Aleksandr Terentev <aleksandr.terentev@interpretica.io>
 */

#define TE_TEST_NAME    "parse-safety/parse_drive"

#include "te_config.h"

#include <string.h>

#include "tapi_test.h"
#include "te_string.h"
#include "tsapi_evo.h"
#include "tapi_file.h"
#include "tsapi_agent.h"
#include "tsapi_build.h"

#include "psafety.h"

/* Upper bound on a crafted request line this test builds. */
#define DRIVE_MAX 8192

typedef enum drive_scenario {
    DRIVE_VALID,
    DRIVE_ROOT_URL,
    DRIVE_HTTP09,
    DRIVE_NO_PATH,
    DRIVE_NO_VERSION,
    DRIVE_UNKNOWN_METHOD,
    DRIVE_UNKNOWN_VERSION,
    DRIVE_EXTRA_SPACES,
    DRIVE_LONG_URL,
    DRIVE_BINARY_JUNK,
} drive_scenario;

#define DRIVE_SCENARIO_LIST \
    { "valid",            DRIVE_VALID            }, \
    { "root-url",         DRIVE_ROOT_URL         }, \
    { "http09",           DRIVE_HTTP09           }, \
    { "no-path",          DRIVE_NO_PATH          }, \
    { "no-version",       DRIVE_NO_VERSION       }, \
    { "unknown-method",   DRIVE_UNKNOWN_METHOD   }, \
    { "unknown-version",  DRIVE_UNKNOWN_VERSION  }, \
    { "extra-spaces",     DRIVE_EXTRA_SPACES     }, \
    { "long-url",         DRIVE_LONG_URL         }, \
    { "binary-junk",      DRIVE_BINARY_JUNK      }

/*
 * Build the crafted request line for a scenario into @p buf. Returns its
 * length. The line carries no trailing CRLF: the server strips it before
 * the parse call, and the harness treats the whole input as one line.
 */
static size_t
build_line(drive_scenario s, unsigned char *buf)
{
    memset(buf, 0, DRIVE_MAX);

    switch (s)
    {
        case DRIVE_VALID:
            memcpy(buf, "GET /index.html HTTP/1.1", 24);
            return 24;

        case DRIVE_ROOT_URL:
            memcpy(buf, "GET / HTTP/1.1", 14);
            return 14;

        case DRIVE_HTTP09:
            memcpy(buf, "GET / HTTP/0.9", 14);
            return 14;

        case DRIVE_NO_PATH:
            /* method only: no path, no version */
            memcpy(buf, "GET", 3);
            return 3;

        case DRIVE_NO_VERSION:
            /* method and path, no version */
            memcpy(buf, "GET /index.html", 15);
            return 15;

        case DRIVE_UNKNOWN_METHOD:
            memcpy(buf, "FROBNICATE /x HTTP/1.1", 22);
            return 22;

        case DRIVE_UNKNOWN_VERSION:
            memcpy(buf, "GET /x HTTP/9.9", 15);
            return 15;

        case DRIVE_EXTRA_SPACES:
            /* collapsed, leading and trailing spaces around the tokens */
            memcpy(buf, "  GET    /x    HTTP/1.1  ", 25);
            return 25;

        case DRIVE_LONG_URL:
        {
            /* "GET " + a long URL + " HTTP/1.1": exercises the tokenizer and
             * the URL store at length (no overflow is expected). */
            size_t n = 0;
            memcpy(&buf[n], "GET /", 5); n += 5;
            memset(&buf[n], 'a', 4000);  n += 4000;
            memcpy(&buf[n], " HTTP/1.1", 9); n += 9;
            return n;
        }

        case DRIVE_BINARY_JUNK:
        {
            /* non-printable bytes, no space delimiter: one bogus token */
            int i;
            for (i = 0; i < 32; i++)
                buf[i] = (unsigned char)(0x01 + i);
            return 32;
        }
    }

    return 0;
}

static const char *
scenario_name(drive_scenario s)
{
    switch (s)
    {
        case DRIVE_VALID:            return "valid";
        case DRIVE_ROOT_URL:         return "root-url";
        case DRIVE_HTTP09:           return "http09";
        case DRIVE_NO_PATH:          return "no-path";
        case DRIVE_NO_VERSION:       return "no-version";
        case DRIVE_UNKNOWN_METHOD:   return "unknown-method";
        case DRIVE_UNKNOWN_VERSION:  return "unknown-version";
        case DRIVE_EXTRA_SPACES:     return "extra-spaces";
        case DRIVE_LONG_URL:         return "long-url";
        case DRIVE_BINARY_JUNK:      return "binary-junk";
    }
    return "?";
}

int
main(int argc, char **argv)
{
    rcf_rpc_server     *rpcs = NULL;
    tapi_job_factory_t *factory = NULL;
    te_string           ta = TE_STRING_INIT;
    drive_scenario      scenario;
    unsigned char       line[DRIVE_MAX];
    size_t              len;
    const char         *target_argv[] = { PSAFETY_TARGET, PSAFETY_INPUT,
                                           NULL };
    int                 code = -1;

    TEST_START;

    TEST_STEP("Parse the scenario parameter");
    TEST_GET_ENUM_PARAM(scenario, DRIVE_SCENARIO_LIST);

    tsapi_evo_analysis_hint(
        "Deterministic boundary and negative HTTP request lines. The "
        "request-line parser must survive each one on the pinned revision "
        "(exit 0 under ASan).");

    TEST_STEP("Resolve the IUT agent and a factory");
    CHECK_RC(tsapi_agent_iut_ta(&ta));
    CHECK_RC(tsapi_agent_iut_factory("pco_drive", &rpcs, &factory));

    TEST_STEP("Build the crafted request line and write it to the agent");
    len = build_line(scenario, line);
    {
        tapi_file_chunk_spec specs[] = {
            { .kind = TAPI_FILE_CHUNK_SPEC_KIND_LITERAL,
              .minlen = len, .maxlen = len,
              .u = { .spec = (const char *)line } },
            { .kind = TAPI_FILE_CHUNK_SPEC_KIND_END },
        };
        CHECK_RC(tapi_file_create_by_spec_ta(ta.ptr, PSAFETY_INPUT, specs));
    }

    TEST_STEP("Replay the crafted request line against the ASan target");
    CHECK_RC(tsapi_build_run_prog(factory, target_argv, &code));

    TEST_STEP("The parser must have survived the request line");
    if (code != 0)
        TEST_VERDICT("parse-safety: the parser did not survive the %s request "
                     "line (exit %d under ASan)", scenario_name(scenario),
                     code);

    RING("parse-safety: the parser survived the %s request line (exit 0, %zu "
         "bytes)", scenario_name(scenario), len);

    TEST_SUCCESS;

cleanup:

    te_string_free(&ta);
    tsapi_agent_factory_free(rpcs, factory);

    TEST_END;
}
