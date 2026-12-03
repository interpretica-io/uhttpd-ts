# Step 2.1: domain (uhttpd-ts)

## Product class and operating environment

uhttpd is the small HTTP server on OpenWrt-based broadband gateways (CPE). A
Qualcomm QSDK device runs it as the LAN-facing web server: it serves the LuCI
configuration interface and bridges HTTP requests to ubus. uhttpd reads an HTTP
request from a client over TCP, usually on the LAN. The first line of the
request is the request line: a method, a request URL, and an HTTP version,
separated by single spaces. `client_parse_request` decodes that line into the
internal request structure the rest of the server uses.

The gateway sits at the edge of the home network. A defect in this parser runs
on every managed device in a fleet. A remote attacker who can open a TCP
connection to the server and send a request line drives it. The failure ranges
from a crashed server (loss of the web interface and the ubus bridge) to memory
corruption reachable from the network, before any authentication applies.

## Actors and roles

- **HTTP client.** It opens a connection and sends a request. The request line
  is attacker-controlled: any host that can reach the listening socket crafts
  it. On a CPE that is any LAN host, and a misconfigured device exposes it to
  the WAN.
- **The uhttpd process.** It reads the request line and calls
  `client_parse_request` on it, in process, before any handler or
  authentication runs. It crashes if the parser crashes.
- **Attacker.** Anyone who can open a TCP connection to the server. No device
  credential is needed. The request line reaches the parser before any uhttpd
  policy applies.

## Interfaces

- **`client_parse_request(struct client *cl, char *data)`.** This is the
  untrusted-input entry under test. `data` is the request line, NUL-terminated,
  with the trailing CRLF already stripped by the caller (`client_init_cb`). The
  function tokenizes it with `strtok` into the method, the URL and the version;
  stores the URL in the request blob (`blobmsg_add_string`); zeroes and fills the
  request structure; looks the method and version up in the `http_methods` and
  `http_versions` tables with the same-unit helper `find_idx`; and returns the
  next client state (`CLIENT_STATE_HEADER` for a recognised request,
  `CLIENT_STATE_DONE` for a malformed one). The HTTP/1.1 request-line grammar
  (RFC 7230 3.1.1) and the uhttpd method and version tables are the owner
  specifications. This function is the attack surface.
- No bus, HAL or SoC is on the request-line parse path. The ubus integration the
  QSDK patch adds is `#ifdef HAVE_UBUS` and is compiled out of the parse
  translation unit (decision D10). The header-field parser
  (`client_parse_header`) and the live ubus-acl and http-conf behaviours the
  earlier suite exercised are daemon-entangled and are out of scope for this
  rebuild (decision D12).

## Data

A request line carries a method, a URL and a version. The parser tokenizes the
line in place and copies the URL into the request blob. A bad token boundary, a
missing token, or a very long URL becomes a memory-safety defect at the
tokenization or the copy if the bounds are not enforced.

## Lifecycle

1. Build. The recipe pulls the pinned source, applies the QSDK patches, and
   compiles the server.
2. Operation. The daemon calls `client_parse_request` once per request, on the
   first line of every request it reads, for the life of the device.

There is no per-request setup beyond the request-line buffer. The lifecycle this
suite tests is one parse call: build the request line, call the parser, and
exercise the malformed paths.

## Applicable standards and regulation

The product class (broadband CPE, sold in the EU) selects the standards.
`decisions.md` (D2) records the choice.

| Source | Why it applies | Clauses used |
|---|---|---|
| RFC 7230 section 3.1.1 | the HTTP/1.1 request-line grammar the parser implements | the method, request-target and version grammar, as conformance and negative requirements |
| ETSI EN 303 645 | a consumer-premises networked device | 5.6 minimise attack surface; 5.13 resilience to invalid input |
| Cyber Resilience Act, Annex I | an EU product with digital elements | (1)(h) protect integrity and availability; (2)(a) no known exploitable vulnerabilities; (2)(b) process inputs safely |
| CWE | the defect taxonomy the threats map to | CWE-125, CWE-787, CWE-674, CWE-835, CWE-20 |

A standard is a source of requirement rows in `requirements.md`. It is not a
checkbox.

## Domain pitfalls

The DUT is a hand-written C tokenizer over attacker-controlled request-line
bytes. Each defect class below feeds a derived requirement and a threat.

- **A request line with a missing token.** `strtok` returns NULL for a missing
  method, URL or version. The code must detect the NULL and classify the request
  as done, not dereference it.
- **A very long URL.** The URL token is copied into the request blob. A long URL
  must not overflow the blob or any fixed buffer on the parse path.
- **An unknown method or version.** `find_idx` returns -1 for a token not in the
  table. The code must handle the negative index, not use it to index the table.
- **Non-printable or non-ASCII bytes.** The request line may carry arbitrary
  bytes up to the stripped CRLF. The tokenizer must treat them as opaque token
  bytes, not read past the NUL terminator.
- **Collapsed, leading and trailing spaces.** Repeated or edge spaces change the
  token boundaries `strtok` produces. The classification must stay safe for every
  boundary.

These pitfalls drive the derived requirements in `requirements.md` (2.2.6) and
the threats in `threat-model.md`.
