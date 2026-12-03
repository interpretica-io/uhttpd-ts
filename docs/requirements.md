# Step 2.2: requirements register (uhttpd-ts)

Every row is tested or excluded with a reason. The `Verification` column names
the group and the test, or states the exclusion. `traceability.md` holds the
two-way map. IDs are stable and never reused.

Classes: F functional; ROB robustness; SEC security; RES resource and capacity
limits; REL reliability and recovery; OBS observability.

| ID | Source | Text | Class | Risk | Assessment | Verification |
|---|---|---|---|---|---|---|
| REQ-PARSE-1 | RFC 7230 3.1.1 | The parser decodes a valid request line (method, request URL, HTTP version) into the request structure and classifies it as a header-reading request. | F | high | unambiguous, verifiable, atomic | deployment/smoke (valid line); parse-safety/parse_drive (valid, root-url, http09) |
| REQ-ROB-1 | derived; EN 303 645 5.13; CRA (2)(b) | On any malformed request line (a missing method, URL or version, an unknown method or version, non-printable bytes), the parser classifies it without a crash and does not read or write out of bounds. | ROB | high | verifiable with ASan + a fuzz campaign | parse-safety/fuzz_parse; parse-safety/parse_drive (enum iterations) |
| REQ-ROB-2 | derived; CWE-787 | A very long URL in the request line does not overflow the request store or any fixed buffer on the parse path. | ROB/SEC | high | verifiable with a long-URL input under ASan | parse-safety/parse_drive (long-url); parse-safety/fuzz_parse |
| REQ-RES-1 | derived; CWE-835 | The parser does a bounded amount of work per request line: the tokenization terminates and does not loop on a crafted line. | RES | medium | verifiable; every input must terminate | parse-safety/parse_drive (all); parse-safety/fuzz_parse |
| REQ-SEC-1 | threat-model T1; CRA (1)(h) | A crafted request line cannot crash the parser (availability of the web interface and the ubus bridge). | SEC | critical | covered by ROB-1..2 under ASan | parse-safety/fuzz_parse |
| REQ-SEC-2 | threat-model T2; CRA (1)(h) | A crafted request line cannot read or write out of bounds in the parser (no out-of-bounds read, no out-of-bounds write). | SEC | critical | verifiable under ASan | parse-safety (ASan); parse-safety/parse_drive |
| REQ-OBS-1 | derived | The parser writes no request URL to a log or to stdout in the build under test. | OBS/privacy | low | verifiable from the trace | deployment/smoke trace |
| REQ-DEP-1 | Step 5 | The parse translation unit builds at the pin with the QSDK patches, the parse entry links into a consumer, and the consumer resolves and runs. | installability | high | verifiable | deployment/prologue (build and link); deployment/build (artifacts) |
| REQ-BASE-1..4 | Step 7 | The agent host posture is clean: no weak password hash or duplicate root; no unexpected setuid, world-writable or ownerless file; no process runs as an unexpected UID. | SEC | medium | verifiable, each with a known-bad control | host-baseline (three checks) |

Excluded, with reason (EN 303 645 clauses that do not apply to a parse function):

| Clause | Reason excluded |
|---|---|
| EN 303 645 5.1 (no universal default passwords) | the request-line parser holds no credentials and runs before authentication |
| EN 303 645 5.3 (software updates) | out of scope for a source function; the recipe and the daemon own update |
| EN 303 645 5.5 (secure communication) | the transport (TLS, the socket layer) is the daemon's, not the parse function's |

## Register assessment (2.3, whole register)

- **Domain coverage.** The single interface (`client_parse_request`) has
  functional, robustness, resource and security rows. The one data class (a
  request URL) has a privacy row (OBS-1). The one lifecycle step under test (a
  parse call) has PARSE-1 and the deployment smoke. No interface, data class or
  tested lifecycle step is without a row.
- **Input coverage.** There is no known memory-safety bug in the request parser
  and no analyzer intake at this pin (recorded, `inputs.md` items 7 and 8), so
  there are no known-bug or analyzer requirement rows; the gap is stated, not
  hidden.
- **Risk.** The critical rows are SEC-1 and SEC-2. They get the deepest tests:
  the fuzz campaign under ASan and the boundary iterations of parse_drive.
