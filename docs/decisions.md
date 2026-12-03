# Decisions (uhttpd-ts)

One entry per non-trivial decision. Each entry gives the context, the options,
the choice, the reason, the consequences, and how a run verifies the choice.

## D1: The DUT is a daemon, so "deployment" means build the parse unit and link

- **Context.** Step 5 wants the platform deployed through its official path and
  checked file by file. uhttpd is a daemon, not a library, and the part under
  test is one function (`client_parse_request`) inside the server. Building and
  running the full daemon (with ubus, TLS, ucode, CGI and the OpenWrt service
  wiring) is not what a parse-safety suite needs, and the earlier script-based
  suite that ran the live daemon with mod-ubus is the design this rebuild
  replaces.
- **Options.** (a) Skip the deployment group. This is forbidden; the group is
  mandatory. (b) Build and run the full daemon image. This is heavy, pulls the
  libubox / ubus / json-c stack, and exercises the socket and handler layers,
  not the request parser. (c) Reproduce the parser's own build: fetch the pinned
  source, apply the QSDK patches, compile the parse translation unit the way the
  recipe compiles it, and link the parse entry into a minimal consumer, then
  check the produced artifacts.
- **Choice.** Option (c). The `deployment` group fetches the pinned uhttpd
  source and the libubox headers, applies the ten QSDK patches, compiles
  `client.c` (the parse translation unit) with `tapi_cc`, and links a small
  consumer that calls `client_parse_request` on a valid request line. It then
  checks the manifest: the parse object built, the consumer built and resolved,
  the libubox header present, and a smoke parse of a valid request line returned.
  The smoke parse runs traced (D4).
- **Reason.** This is the part of "how the product is assembled" that this repo
  owns and can reproduce with no hardware. It catches a build regression, a link
  regression, or a parse-entry signature change. That is the group's purpose.
- **Consequences.** The install manifest is the build artifacts, not system
  files. This group does not exercise the OpenWrt cross-build, the daemon service
  wiring, or the socket path. `open-questions.md` records that limit.
- **Verification.** The deployment group runs in every dispatcher run. It fails
  if the build, the link, or the smoke parse fails.

## D2: Applicable standards

- **Choice.** RFC 7230 section 3.1.1 (the HTTP/1.1 request-line grammar), ETSI
  EN 303 645 (5.6, 5.13), CRA Annex I ((1)(h), (2)(a), (2)(b)), and the CWE
  taxonomy. See `domain.md`.
- **Reason.** The DUT is broadband CPE middleware, sold in the EU, that parses
  attacker-controlled network input. The request-line grammar and the
  input-resilience clauses are the ones a request-line parser can meet. The rest
  of EN 303 645 (passwords, update, secure communication) does not apply to a
  parse function. `requirements.md` excludes those clauses with a reason.
- **Verification.** Every applicable clause has a requirement row.

## D3: Modules used, and why not a script

- **Fuzzing.** Use `tapi_fuzz` (tsf-fuzz) with a sanitizer build through
  `tapi_cc` (tsf-devtool). Do not hand-roll a `build-fuzz.sh`, a libFuzzer
  binary, and a key=value parse. The pre-skill version of this suite drove the
  live server and agent-side shell runners (`mem-audit/run.sh`,
  `ubus-audit/run.sh`, `http-audit/run.sh`) and read back `key=value` output,
  which is the forbidden pattern. This rebuild replaces it.
- **Host baseline.** Use `tapi_fs` (tsf-fs) for the account audit and the
  filesystem-permission audit. Use a `tapi_rpc` walk of `/proc/<pid>/status` for
  the per-process owning-user check. No command output is parsed.
- **Build, link and smoke.** Use `tapi_cc` (tsf-devtool) on the agent. Source
  fetch and patch application run one program per step through `tapi_job` with an
  argv array and no shell; that is deployment provisioning, which the hard rule
  exempts.
- **Reporting.** Use one `tapi_cybersec_report` per security test, and
  `tapi_kernel_issues` where tsf-fs reports.
- **External chain declared.** tsf_devtool, tsf_kernel, tsf_cybersec, tsf_fs,
  tsf_fuzz (`conf/external.yml`, `conf/builder.conf`).

## D4: The tracing exception (the one accepted script)

- **Context.** Step 9 requires every scenario traced. There is no `tapi_strace`.
- **Choice.** Run `strace` as one program through `tapi_job`, with an argv array
  and no shell. Wrap the trace around the deployment smoke parse. Parse the
  output in one function in `lib/` (`tsapi_trace_*`). That function fails on any
  line it cannot parse.
- **Reason.** This is the one accepted exception class: the capability exists
  only as a program.
- **Consequences.** One parser, one decision entry. A trace it cannot read is a
  test error, never an empty-result pass.

## D5: Keep crashing inputs out of the repo

- **Context.** The ODE rule keeps crashing repro inputs out of the suite repos.
- **Choice.** The boundary driver and any reproduction build their crafted input
  at run time and write it to the agent. The suite commits no crashing corpus.
- **Reason.** No plug-and-play crashing artifact in the repo.
- **Verification.** A pre-open `grep` finds no committed corpus file.

## D6: Agent topology: one localhost IUT

- **Context.** A parse function has no network peer of its own: the crafted
  request line is handed to the in-process entry.
- **Choice.** Use one IUT agent on localhost. Model the remote attacker as the
  crafted request line that the test hands to the parse entry. That is the real
  reachability. The host-baseline group audits the IUT agent itself.
- **Consequences.** The suite needs no peer, attacker or observer agent. See
  `topology.md`.

## D7: What the fuzz campaign fails on

- **Context.** The revision under test is the QSDK-hardened uhttpd, so the
  request-line parser is expected to survive the campaign rather than crash on
  contact. The fuzz gotcha of a knowingly-crashy pin still applies defensively: a
  harness that dies on startup would finish with no statistics and look like a
  clean run.
- **Options.** (a) Fail `fuzz_parse` on any crash. A crash on this pin would be a
  new finding, but the first crash is nondeterministic and does not belong in a
  committed TRC entry. (b) Make the campaign assert only that it really fuzzed,
  log any crash, and fail only when the campaign neither made progress nor
  reached a parser frame.
- **Choice.** Option (b). The campaign runs single-process, not forked. The
  tapi_fuzz built on lasirena parses the final `stat::` block of a
  single-process run, and a single-process libFuzzer saves the first defect it
  hits as a `crash-`/`oom-`/`leak-` artifact under the artifact prefix. Fork mode
  does neither (its periodic stats are not parsed and it does not persist the
  artifacts), so a forked run over a clean DUT would wrongly look like it never
  fuzzed. The iteration passes when `tapi_fuzz_check_progress` reports enough
  execs, or when a collected crash is a real defect (a saved
  `crash-`/`oom-`/`leak-` artifact, a replay whose sanitizer report kind is not
  NONE, or a signature naming `client_parse_request` / `client.c` or a resource
  fault). It fails only when neither holds, which is a broken harness. The
  execs count is the reliable "did it fuzz" signal; the coverage threshold is
  set to 0, because SanitizerCoverage is scoped to `client_parse_request` by
  the allowlist and the clean parser rejects random input at the same early
  token check, so libFuzzer grows no new coverage feature and reports coverage
  0 even after millions of execs (the same reason dnsmasq-ts and umdns-ts set
  their coverage threshold to 0). Deterministic reachability of each parse path
  stays in `parse_drive`, not in the coverage count. The campaign sets
  `rss_limit_mb` and `-malloc_limit_mb` so an oversized allocation would abort
  deterministically as an `oom-` artifact.
- **Reason.** This keeps the "did it really fuzz" check as the pass criterion and
  keeps any nondeterministic crash out of TRC. On the hardened pin the progress
  check is expected to pass with no defect saved.
- **Consequences.** A brand-new crash class the fuzzer finds shows in the log and
  the report, not as an iteration failure. `open-questions.md` records that
  triaging a fuzz crash into new-versus-known is deferred.
- **Verification.** `fuzz_parse` fails only if the campaign neither fuzzed nor
  reached a parser frame.

## D8: host-baseline audits are informational, controls are the guarantee

- **Context.** Each host-baseline check has an audit iteration over the live
  agent host and a control iteration over a crafted fixture. The audit result
  depends on the host the agent runs on.
- **Choice.** The committed `conf/trc.xml` expects the audit iterations to pass,
  which is the posture of a clean target. The control iterations (an audited
  fixture with one planted weakness each) are the regression guards that fail
  deterministically if a check stops working. On a host that is not hardened, the
  audit legitimately reports that host's posture as an unexpected result.
- **Reason.** Baking one host's state into a portable suite would carry
  irrelevant exceptions or hide a genuine weakness. Keeping the audit true to the
  live host and the guarantee in the controls is portable across the suites.
- **Verification.** The control iterations pass; the audit iterations pass on a
  clean host and report that host's posture otherwise.

## D9: host-baseline is parked pending a skill correction

- **Context.** The owner of the internal-skill signalled that the host-baseline
  group should target the DUT, not the machine the agent runs on, and that Step 7
  as written may be wrong. See the wdmp-c-ts decision D9 and
  `host-baseline-skill-feedback.md`.
- **Choice.** Freeze the host-baseline group in its current working state. Do not
  close its Step 7 gaps, because the group's subject is being redefined and that
  work would be thrown away. Keep the group present and passing its controls so
  the suite still builds and runs.
- **Reason.** Reworking host-baseline to the current Step 7 and then again to the
  correction is wasted effort. The rest of the suite is DUT-focused.
- **Consequences.** When the corrected skill lands, rework host-baseline to its
  new definition and sweep the change across the suites. Until then the two audit
  iterations report the lab host (D8).
- **Verification.** Deferred to the corrected definition.

## D10: Isolate the parse entry with function sections, dead-code strip and a coverage allowlist

- **Context.** `client_parse_request` lives in `client.c`, which also holds the
  whole client state machine: the request and header read callbacks, the error
  and response helpers, the ustream and uloop wiring, and the TLS path. Those
  reference the daemon globals and many other translation units (utils.c,
  handler.c, the ustream and uloop libraries, libubus). Compiling the whole
  daemon to reach one parse function is out of scope, and copying the function
  into the suite would break "build it the way the recipe builds it."
- **Options.** (a) Copy `client_parse_request` into the suite. This drifts from
  the pin and is forbidden by the hard rule's spirit. (b) Build the whole daemon
  and stub nothing. Heavy and off-target. (c) Build the real `client.c`
  translation unit with `-ffunction-sections -fdata-sections`, and link the
  consumer and the fuzz target with `-Wl,--gc-sections`, so the linker keeps only
  the one parse entry and drops the rest.
- **Choice.** Option (c). `client_parse_request` is `static`, so the consumer and
  the harness `#include "client.c"` and call it in their own translation unit.
  Its only cross-unit reference is `blobmsg_add_field` (`blobmsg_add_string` is
  `static inline` in `<libubox/blobmsg.h>` and inlines to it); its only same-unit
  callee is `find_idx`, kept by that reference, and it reads the `conf` global and
  the method and version tables, all in `client.c`. The consumer and the harness
  each provide a one-line stub for `blobmsg_add_field` (it reads the value bytes,
  so a bad pointer from the parser still faults under ASan). With dead-code strip
  the linker keeps `client_parse_request` and `find_idx` and drops every other
  function in `client.c`, so their unresolved references to the daemon and to
  `ustream`, `uloop`, `uh_handle_request` and the TLS path never need resolving.
  This was validated locally on the patched pin: `client.c` compiles against only
  the uhttpd headers and the libubox headers, without `-DHAVE_UBUS`, `-DHAVE_TLS`
  and `-DHAVE_UCODE`, and a consumer that calls only `client_parse_request` links
  clean with dead-code strip and one stubbed symbol, and returns
  `CLIENT_STATE_HEADER` for a valid request line.
- **Reason.** This drives the real, pinned, patched parser from the real
  translation unit, with no copy of the parse logic, and keeps the whole daemon
  and all of libubox out of the build. It is the smallest linkable unit that
  exposes the parse entry, as Step 5 and the task ask when a daemon cannot be
  reduced to a library.
- **Consequences.** The parse translation unit is built without `-DHAVE_UBUS`,
  so `uhttpd.h` pulls in only the libubox headers (`list.h`, `blob.h`,
  `blobmsg.h`, `ustream.h`, `uloop.h`, `utils.h`), no libubus and no json-c.
  libubox is fetched for its headers only and is never built, because its cmake
  hard-requires json-c, which the lab host lacks (the umdns-ts lesson). `conf`
  defaults to zero in the harness, which sets `connection_close` on the request;
  that does not change the memory-safety behaviour of the tokenization under
  test.
- **The fuzz target needs one more flag.** The deployment build has no sanitizer
  coverage, so `-Wl,--gc-sections` drops the daemon functions cleanly. The
  parse-safety build adds `-fsanitize=fuzzer`, which instruments every function
  with SanitizerCoverage and places a PC-table (`__sancov_pcs`) that the coverage
  runtime keeps whole; that table holds a pointer to every function, which roots
  the daemon functions and defeats gc-sections (the link then fails on their
  callees `ustream_printf`, `uloop_timeout_set`, `uh_handle_request`,
  `uh_split_header`, the TLS helpers). The fix is to restrict coverage to the
  parse entry with `-fsanitize-coverage-allowlist=parse-safety/cov-allowlist.txt`
  (`fun:client_parse_request`, `fun:LLVMFuzzerTestOneInput`), so no coverage
  reference roots the daemon functions, gc-sections drops them, and only
  `client_parse_request` is linked and fuzzed. This is the dnsmasq-ts and
  umdns-ts technique for isolating one function out of a monolithic daemon.
- **AddressSanitizer roots a second thing: a static dispatch table.** The native
  run found that the coverage allowlist alone was not enough: the parse-safety
  prologue still failed to link because `client_header_cb` (and its whole call
  graph) survived gc-sections. The cause is `client.c`'s static read-callback
  table `read_cbs[] = { client_init_cb, client_header_cb, client_data_cb }`.
  AddressSanitizer instruments and registers every global, and on a toolchain
  where ASan global dead-stripping is off (the Linux default) that registration
  roots `read_cbs`, which roots all three callbacks and everything they reach,
  so gc-sections cannot drop them and their daemon callees (`ustream_printf`,
  `uloop_timeout_set`, `uh_handle_request`, `uh_split_header`, the chunked and
  tls helpers) are undefined. This is the umdns-ts `queries`/`avl_strcmp` class
  of defect. The deployment consumer does not hit it because it is not built
  with ASan. The fix has two parts: the ASan target passes
  `-fsanitize-address-globals-dead-stripping`, which makes ASan register globals
  in the dead-strip-compatible form so gc-sections drops the unreferenced
  `read_cbs` and the whole kept graph (this is the default on macOS, which is
  why the first local validation did not show the failure); and the harness
  ships link-only stubs for that graph's cross-unit callees as a portable
  fallback, so the link resolves even on a toolchain where the global is still
  kept. None of the stubbed functions is ever executed, because the harness
  calls only `client_parse_request`, which is on no path to the read callbacks.
  The exact set of callees that survives depends on the compiler's inlining (the
  native run showed six; a local build with the flag off showed fourteen), so
  the harness stubs the full observed graph, a superset of any one toolchain's
  set.
- **Verification.** The deployment and parse-safety prologues build with these
  flags; a link failure fails the group. The isolation was validated locally on
  macOS: the consumer links clean with `-dead_strip`; the ASan target links
  clean with the globals-dead-stripping flag (the primary fix), and also links
  clean with the flag forced off at both `-O1` and `-O2` (the stub fallback
  resolves the rooted graph). The `-fsanitize=fuzzer` coverage-allowlist link
  itself is reproduced from the dnsmasq-ts and umdns-ts native runs; Apple clang
  ships no libFuzzer.

## D11: The QSDK memory-safety fixes are in utils.c, out of scope for this rebuild

- **Context.** The QSDK patch set fixes two memory-safety defects: patch 0007 (a
  one-byte overflow write in `uh_urldecode`) and patch 0009 (an off-by-one
  out-of-bounds read in `uh_b64decode`). Both are in `utils.c`, in the URL-decode
  and base64-decode helpers, not in the request-line parser.
- **Choice.** The DUT of this rebuild is the HTTP request parser
  (`client_parse_request` in `client.c`). The `utils.c` decoder defects are not
  reachable from the request-line parse path and are not reproduced here. The
  earlier uhttpd-ts suite covered them with an unpatched control
  (`mem-safety/decode`); that work is preserved on `main`.
- **Reason.** A parse-safety rebuild scopes to one parse entry. Pulling the
  decoder helpers in would widen the DUT past the request parser.
- **Consequences.** `known-bugs` records this as a status, not a reproduction.
  If the request parser itself is later found to call a defective decoder on the
  parse path, that is a new finding triaged under D7.
- **Verification.** `known-bugs/status` records the out-of-scope reason.

## D12: The live ubus-acl and http-conf groups are out of scope for this rebuild

- **Context.** The earlier uhttpd-ts suite had three groups: the memory-safety
  decoder audit, a live `ubus-acl` group, and a live `http-conf` group. The
  latter two ran the live uhttpd daemon with mod-ubus and checked ubus access
  control and HTTP configuration behaviour over a running server.
- **Choice.** Those two groups are dynamic daemon behaviours, not request-parser
  memory safety. They need a live-daemon rig (the forbidden script-driven pattern
  this rebuild removes) and they do not map to the `client_parse_request` entry.
  They are out of scope for this parse-safety rebuild and are not reproduced.
- **Reason.** The rebuild's DUT-focused core is the request-line parser. Keeping
  the live rig would reintroduce the pattern the hard rule forbids.
- **Consequences.** The ubus access-control and HTTP-configuration behaviours are
  not covered by this rebuild. `open-questions.md` OQ-1 records the gap. The
  earlier live groups remain on `main` for reference.
- **Verification.** Recorded here and in `open-questions.md`; no live group runs.
