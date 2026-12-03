# Step 3.4: security test ideas (uhttpd-ts)

Each idea becomes a test, or it is rejected with a reason. The implemented ones
are security rows in `requirements.md` and tests in a security group (Step 8).

| Idea | Source | Decision |
|---|---|---|
| Fuzz `client_parse_request` under ASan, seeded from one valid request line. | T1, T2, hot spot | parse-safety/fuzz_parse |
| A valid request line parses and classifies as a header-reading request. | REQ-PARSE-1 | parse-safety/parse_drive (iteration: valid); deployment/smoke |
| The root URL ("GET / HTTP/1.1"). | REQ-PARSE-1 boundary | parse-safety/parse_drive (iteration: root-url) |
| An HTTP/0.9 request line. | REQ-PARSE-1, ROB-1 | parse-safety/parse_drive (iteration: http09) |
| A request line missing the path or the version token. | T1, ROB-1 | parse-safety/parse_drive (iterations: no-path, no-version) |
| An unknown method or an unknown version. | T3, ROB-1 | parse-safety/parse_drive (iterations: unknown-method, unknown-version) |
| Leading, collapsed and trailing spaces around the tokens. | T3, T4, ROB-1 | parse-safety/parse_drive (iteration: extra-spaces) |
| A very long URL in the request line. | T2, ROB-2 | parse-safety/parse_drive (iteration: long-url) |
| Non-printable bytes with no space delimiter. | T1, ROB-1 | parse-safety/parse_drive (iteration: binary-junk) |
| Request URL appears in a log or stdout during a parse. | OBS-1 | deployment/smoke trace |

Rejected, with reason:

| Idea | Reason rejected |
|---|---|
| The `uh_urldecode` one-byte overflow (patch 0007) and the `uh_b64decode` off-by-one OOB read (patch 0009). | These are `utils.c` decoder-helper defects, not reachable from the request-line parser under test. The earlier suite covered them with an unpatched control; a request-parser rebuild does not (`findings-intake.md`, `decisions.md` D11). |
| ubus access-control and HTTP-configuration behaviour of the live server. | Dynamic daemon behaviours that need a live-daemon rig, not request-parser memory safety. Out of scope for this rebuild (`decisions.md` D12). |
| Header-field parsing (`client_parse_header`), chunked body and Content-Length handling. | `client_parse_header` is daemon-entangled: it calls the error and completion helpers that pull in the whole daemon, so it cannot be isolated in process like the request-line parser. Out of scope; the request-line parser is the DUT. |

The request-line parser's whole memory-safety surface is reachable from EP-1
(the request line), so every in-scope threat has a test above.
