# Step 2.5: traceability (uhttpd-ts)

Kept against the `@par Requirements` lines in each test's `package.xml`. The
report regenerates it; this file is the hand-kept copy.

## Requirement to tests

| Requirement | Tests and iterations |
|---|---|
| REQ-PARSE-1 | deployment/smoke (valid line parses); parse-safety/parse_drive (valid, root-url, http09) |
| REQ-ROB-1 | parse-safety/fuzz_parse; parse-safety/parse_drive (no-path, no-version, unknown-method, unknown-version, extra-spaces, binary-junk) |
| REQ-ROB-2 | parse-safety/parse_drive (long-url); parse-safety/fuzz_parse |
| REQ-RES-1 | parse-safety/parse_drive (all); parse-safety/fuzz_parse |
| REQ-SEC-1 | parse-safety/fuzz_parse |
| REQ-SEC-2 | parse-safety/fuzz_parse (ASan); parse-safety/parse_drive (all, under ASan) |
| REQ-OBS-1 | deployment/smoke (the parse runs traced) |
| REQ-DEP-1 | deployment/prologue (build and link); deployment/build (artifacts present) |
| REQ-BASE-1 | host-baseline/accounts |
| REQ-BASE-2 | host-baseline/accounts (a second UID-0 account) |
| REQ-BASE-3 | host-baseline/fs_perms |
| REQ-BASE-4 | host-baseline/proc_users |

## Test to requirements

| Test | Requirements |
|---|---|
| host-baseline/accounts | REQ-BASE-1, REQ-BASE-2 |
| host-baseline/fs_perms | REQ-BASE-3 |
| host-baseline/proc_users | REQ-BASE-4 |
| deployment/prologue | REQ-DEP-1 (build and link) |
| deployment/build | REQ-DEP-1 (artifacts present) |
| deployment/smoke | REQ-PARSE-1, REQ-OBS-1 |
| parse-safety/parse_drive | REQ-PARSE-1, REQ-ROB-1, REQ-ROB-2, REQ-RES-1, REQ-SEC-2 (valid, root-url, http09, no-path, no-version, unknown-method, unknown-version, extra-spaces, long-url, binary-junk) |
| parse-safety/fuzz_parse | REQ-SEC-1, REQ-SEC-2, REQ-ROB-1, REQ-ROB-2 (the campaign fuzzed; crashes per D7) |
| known-bugs/status | none (records that no request-parse defect reproduces at the pin) |
| analyzer/status | none (records absence of an analyzer report) |

## Requirements with no test

None. The excluded EN 303 645 clauses (5.1, 5.3, 5.5) are listed in
`requirements.md` with their exclusion reason; they are not requirements of this
suite.

This map is the plan for the groups of Steps 6 to 8. Each test lands with the
`@par Requirements` line that this map names. A run confirms the map.
