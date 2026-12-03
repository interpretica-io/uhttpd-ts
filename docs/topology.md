# Step 6: agent topology (uhttpd-ts)

See decision D6 in `decisions.md`.

| Role | Agent | Placement | Privilege | Used by | Why separate |
|---|---|---|---|---|---|
| IUT | `Agt` | local (localhost) | root (for the host-baseline reads) | all groups | the machine under test |

The DUT is an HTTP request-line parse function. It has no network peer, no
privileged operation of its own, and no remote attacker position that a second
agent would hold. The threat model (EP-1) is a crafted request line handed to
the in-process entry. The test builds that request line and calls the parser on
the IUT agent. That is the real reachability, so one agent is correct here.

Tests take the agent by role through the `lib/` helper (`tsapi_agent`), with the
first agent RCF reports as the IUT. No test hard-codes an agent name or a
loopback address.

What the localhost configuration cannot assess: nothing in this suite. The
parser's reachability is in process, so localhost assesses it fully. The
host-baseline group audits the IUT agent itself, which is the engine host under
localhost; that is correct for a posture baseline of the machine the suite runs
on. The live-daemon socket path, the header-field parser, and the ubus and CGI
handlers that the earlier suite exercised are out of scope for this
request-parser rebuild (decisions D1 and D12, `open-questions.md` OQ-1).
