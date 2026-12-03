# Step 3.1: threat model (uhttpd-ts)

## Assets

- **The web interface and the ubus bridge.** uhttpd serves the LuCI interface
  and bridges HTTP to ubus. A crash of the request parser crashes the uhttpd
  process and the device loses its web management surface.
- **Integrity of the device memory.** An out-of-bounds write in the uhttpd
  process is a foothold on the gateway, reachable before any authentication.
- **The host.** Memory corruption in the uhttpd process runs as the server's
  user on the gateway.

## Trust boundaries and entry points

There is one entry point under test.

- **EP-1: an HTTP request line.** uhttpd reads the first line of a request from a
  client over TCP. It strips the trailing CRLF and calls `client_parse_request`
  on the request line. The bytes are attacker-controlled: any host that can open
  a connection to the listening socket sends them. No device credential is
  needed, and the request line reaches the parser before any handler or
  authentication runs.

The socket layer, the request-body handling, the header-field parser
(`client_parse_header`), the CGI and ubus handlers, and the TLS path belong to
the daemon, not to this request-line parse function. This suite treats the
request-line bytes as attacker-controlled and tests the parser from EP-1 inward.

## Threats per entry point (STRIDE at EP-1)

| ID | STRIDE | Threat | CWE | Pitfall (domain.md) |
|---|---|---|---|---|
| T1 | Denial of service | A crafted request line crashes the parser (a NULL token dereference, an out-of-bounds read), stopping the web interface. | CWE-125, CWE-476 | a missing token; non-printable bytes |
| T2 | Elevation of privilege | A crafted request line corrupts memory (an out-of-bounds write on the URL store or a fixed buffer), giving a foothold in the uhttpd process. | CWE-787 | a very long URL |
| T3 | Tampering | A malformed request line (an unknown method or version, collapsed spaces) yields a wrong classification that mis-routes the request. | CWE-20 | unknown method or version; collapsed spaces |
| T4 | Denial of service | A crafted request line makes the tokenizer do unbounded work. | CWE-835 | pathological token boundaries |

## Existing controls

- The parser checks every `strtok` result for NULL before use, checks the
  `find_idx` result for a negative index before indexing the table, and stores
  the URL through the blob API. The QSDK request-parser patches (0002, 0003,
  0010) harden the header-field path; the request-line path is the one under
  test here. This suite proves the request-line controls hold at the pin; it does
  not assume them.

A claimed control is a requirement row and a test target. The NULL-token and
negative-index checks are REQ-ROB-1; the URL-store bound is REQ-ROB-2.

## Rating

| Threat | Impact | Likelihood | Rating | Depth |
|---|---|---|---|---|
| T2 | high (foothold) | medium (needs a reachable write) | critical | fuzz under ASan + long-URL iteration |
| T1 | high (fleet DoS) | high (easy to craft) | critical | fuzz under ASan + missing-token and binary-junk iterations |
| T3 | medium (wrong classification) | medium | medium | unknown-method, unknown-version and extra-spaces iterations |
| T4 | low (bounded tokenizer) | low | low | fuzz under ASan |

The rating sets the depth. Every threat has a test or a recorded reason in
`security-ideas.md`.
