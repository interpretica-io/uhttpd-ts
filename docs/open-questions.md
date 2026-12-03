# Step 2.4: open questions and assumptions (uhttpd-ts)

The suite proceeds on the marked assumptions. It does not wait for an answer.

## Open questions

- **OQ-1: deployment and reachability scope.** This suite reproduces the parse
  translation unit build and drives `client_parse_request` in process
  (decision D1). It does not build the full daemon, run the socket layer, or
  exercise the header-field parser, the request body, the CGI or ubus handlers,
  or the TLS path. A defect that only appears in the live daemon's request
  handling is out of this suite's reach. The earlier daemon-driven suite covered
  the ubus access-control and HTTP-configuration surface (decision D12); this
  rebuild is request-parser focused.
- **OQ-2: header-field parser not isolated.** `client_parse_header` is the
  natural companion to the request-line parser, but it calls the error and
  completion helpers (`uh_header_error`, `client_header_complete`,
  `uh_handle_request`) that pull in the whole daemon, so it cannot be isolated in
  process the way `client_parse_request` can. Its memory-safety-relevant
  primitive (`uh_split_header` in utils.c) is self-contained and could be driven
  separately in a later increment. Affects REQ-ROB-1.
- **OQ-3: fuzz-crash triage.** If the `parse-safety/fuzz_parse` campaign finds a
  crash on this pin (decision D7), telling a new class from a known one needs a
  signature allow-list the campaign checks against. That triage is deferred.
  Until it exists, `fuzz_parse` fails only on a campaign that did not run or did
  not reach the parser, and any crash is logged. Affects REQ-SEC-1.

## Assumptions

- **A1.** The pinned uhttpd upstream commit
  `7e64e8bad2415cec0a6d9770ec379db54273c7a7` (PKG_RELEASE 5) with the QSDK
  `win_qsdk.common.1.0.r50` patches is the revision under test. The patches apply
  cleanly and the request-line parse path compiles without `-DHAVE_UBUS`
  (decision D10, validated locally).
- **A2.** The HTTP request-line grammar is as RFC 7230 section 3.1.1 defines it
  and as the uhttpd `http_methods` and `http_versions` tables implement it.
- **A3.** `client_parse_request` is the parse entry under test. It is the first
  function uhttpd calls on an incoming request, before any handler or
  authentication, and it is isolatable in process (decision D10). Its one
  cross-unit reference, `blobmsg_add_field`, is stubbed; no libubox object is
  built.
