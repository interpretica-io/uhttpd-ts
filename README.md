# uhttpd-ts

A Test Environment (TE) security suite for the HTTP request parser of uhttpd as
Qualcomm QSDK ships it. uhttpd is the small HTTP server on QSDK's OpenWrt-based
devices; it reads an HTTP request from a client and parses the request line
before any handler or authentication runs. The untrusted-input entry under test
is `client_parse_request` in `client.c`.

This suite follows the internal-create-ts standard. The `docs/` directory holds
the assessment that the tests come from: the domain study, the requirements
register, the threat model, the intake of the known findings, and the
decisions. Read `docs/` first.

## Target

- uhttpd at the commit QSDK pins (`git.openwrt.org/project/uhttpd.git` @
  `7e64e8bad2415cec0a6d9770ec379db54273c7a7`, PKG_RELEASE 5, 2025-07-06), with
  the QSDK `win_qsdk.common.1.0.r50` patches
  (`clo/qsdk/oss/system/openwrt_repo` @ `16fe32f0`), vendored under
  `dut/qsdk-r50/patches/` (ten patches).
- Parse entry: `client_parse_request(struct client *cl, char *data)`, the HTTP
  request-line parser (method, request URL, HTTP version).
- libubox is pinned at the commit QSDK pins
  (`49056d178f42da98048a5d4c23f83a6f6bc6dd80`) and fetched for its headers only;
  it is never built, because its cmake hard-requires json-c, which the lab host
  lacks.

## Isolating the parser

`client_parse_request` is one `static` function inside the uhttpd client state
machine in `client.c`. The suite builds the real, patched `client.c`
translation unit with `-ffunction-sections -fdata-sections` and links the
consumer and the fuzz target with `-Wl,--gc-sections`, so the linker keeps only
the parse entry and its same-unit helper `find_idx` and drops every other
function, with their references to the daemon, to ustream, to uloop and to the
TLS path. The consumer and the harness `#include "client.c"` (the entry is
static) and provide a one-line stub for the single cross-unit symbol the entry
references, `blobmsg_add_field` (`blobmsg_add_string` is `static inline` in
`<libubox/blobmsg.h>` and inlines to it). No libubox object is built or linked.
The unit is compiled without `-DHAVE_UBUS`, `-DHAVE_TLS` and `-DHAVE_UCODE`, so
`uhttpd.h` pulls in only the libubox headers.

The fuzz build adds `-fsanitize=fuzzer`, whose SanitizerCoverage PC-table would
otherwise root the dropped daemon functions and break the link, so coverage is
scoped to the parse entry with
`-fsanitize-coverage-allowlist=parse-safety/cov-allowlist.txt`
(`fun:client_parse_request`, `fun:LLVMFuzzerTestOneInput`). AddressSanitizer
also roots `client.c`'s static read-callback table `read_cbs[]` (which points
at `client_header_cb` and the other read callbacks), so the build also passes
`-fsanitize-address-globals-dead-stripping` to let gc-sections drop that global,
and the harness ships link-only stubs for the callbacks' daemon callees as a
portable fallback (never executed; the harness calls only
`client_parse_request`). This is the dnsmasq-ts and umdns-ts technique. See
`docs/decisions.md` D10.

## Groups

1. `host-baseline`: the posture of the agent host (accounts, filesystem
   permissions, per-process owner). Parked per decision D9; present and passing
   its controls.
2. `deployment`: fetch the pinned source and libubox headers, apply the QSDK
   patches, build the parse translation unit, link the parse entry into a
   consumer, then check the artifacts and a traced smoke parse (decision D1).
3. `parse-safety`: drive `client_parse_request` with `tapi_fuzz` under
   AddressSanitizer, plus deterministic boundary and malformed request-line
   iterations.
4. `known-bugs`: a status test. No memory-safety defect reproduces in the
   request-parse path at this pin (`docs/findings-intake.md`). The QSDK memory
   fixes (patch 0007 `uh_urldecode`, patch 0009 `uh_b64decode`) are in `utils.c`,
   out of scope for the request-parser rebuild (decision D11); the live ubus-acl
   and http-conf behaviours are out of scope too (decision D12).
5. `analyzer`: empty. No analyzer report was provided (`docs/inputs.md`).

## Run

The suite expects TE as a sibling checkout:

```sh
git clone https://github.com/interpretica-io/test-environment ../test-environment
./scripts/run.sh guess --cfg=localhost
```

Read the result from the build directory: `cat log.txt` for the per-iteration
PASSED and FAILED lines, and `./scripts/html-log.sh` for the report.

## Conformance

`scripts/check-conformance.sh` runs the mechanical gates: no-slop prose, the
hard rule (no script or parsed tool output as test logic), the mandatory
assessment docs, the mandatory groups, and `tapi_fuzz` in place of a hand-rolled
fuzzer. The final gate is a dispatcher run with the expected pass pattern.

## Requirements

clang with the sanitizers and libFuzzer, git, patch, and the TE build
prerequisites. The external `tsf-*` chain (tsf-devtool, tsf-kernel,
tsf-cybersec, tsf-fs, tsf-fuzz) is declared in `conf/external.yml` and built by
the TE Builder.
