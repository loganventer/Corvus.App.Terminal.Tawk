# ADR 0001: Integration accounts

## Contents

- [Status](#Status)
- [Context](#Context)
- [Decision](#Decision)
- [Consequences](#Consequences)
- [Rejected options](#Rejected%20options)

<a id="Status"></a>

## Status

Accepted on 2026-11-28, decided with the owner. Amends the out-of-scope line on agents sending on their own in [INTENT](../../INTENT.md).

<a id="Context"></a>

## Context

Until now every send by a program waits for the owner in the Agentic tab, apart from an agent's plain answers in the owner's chat. A business that runs its own messaging on a dedicated number, here Corvus Studio on its own SIM, cannot work that way: its messages are text and links, they go out unattended, and nobody is at the keyboard to approve each one.

The risk is that the same door lets a program reach the owner's personal accounts, or send without limit if it is compromised. The exception therefore has to be narrow, named, capped, visible and removable with one switch.

<a id="Decision"></a>

## Decision

One named integration, `corvus-studio`, may send text and links without per-message approval on one designated account, labelled `studio`. Every other case keeps its approval. The rules:

1. **Names.** The integration is `corvus-studio` and the account label is `studio`. Both are fixed in the `[integration]` settings.
2. **Own identity.** The integration authenticates on the control socket with its own token file beside the socket, created with owner-only permissions. Its control origin is `integration`. It is never treated as `cli`, and every place that branches on the origin handles `integration` explicitly, so an unhandled origin falls to the strictest behaviour (asks, or refuses).
3. **Token handling.** The token is compared in constant time. A personal agent connection can never claim origin `integration`, whatever it sends in `hello`.
4. **Visibility.** An integration session sees only the designated account. Every other account answers `not_found`, for reads and for writes, so the session cannot tell that the account exists.
5. **Operations.** An allowlist names the operations an integration session may call. Anything not on it is refused.
6. **Content.** Text and links go out unattended. Files, voice notes, photos and any other attachment are never sent unattended. Ambiguity in the plan (the operation allowlist leaves out send_file, while a later step has files wait for approval) was settled the fail-closed way: an integration session cannot send a file at all, and its send_file answers not_allowed. The policy engine still answers ask for a file, and send_file only needs adding to the allowlist if the owner decides files should wait for approval instead.
7. **First contact.** The first message to a number that has never written to the account always asks. A number counts as known once the account has received at least one message from it.
8. **Caps.** Ten sends a minute, 120 an hour and 800 a day for the integration as a whole, counted in sliding windows. The counts are rebuilt from the automation log, so a restart does not reset them. A send over a cap is refused, not queued, and the refusal is logged.
9. **Idempotency.** A send may carry a `client_ref`. A second send with the same `client_ref` returns the first result and sends nothing.
10. **Kill switch.** One key in Settings turns the integration off. Turning it off cuts every integration session at once, revokes the token and refuses new connections. Turning it on is checked: the account must exist, run on the whatsmeow backend and be unlocked. The integration may switch itself off over the control socket, but never on, and cannot change any `[integration]` setting.
11. **Audit.** Every integration send, asked, refused or sent, is a row in the automation log and shows in the Agentic tab history marked as an integration row, with the chat, the `client_ref` and a short excerpt of the text.
12. **Events.** The integration subscribes to the designated account's events only, and always receives received messages. A `security_change` event is pushed when WhatsApp reports that a contact's security code changed or a new device was linked, so the integration can freeze that contact. The event is also noted to personal sessions.
13. **Backend.** The integration is allowed only on the whatsmeow backend. On any other backend turning it on is refused. The Baileys sidecar is not supported, because the security events come from whatsmeow only.
14. **Unattended start.** The integration needs a running tawk with the database unlocked. After a restart the owner attaches the tmux session and types the passphrase. Nothing is stored unencrypted to avoid that. A watchdog restarts a crashed tawk into the same tmux session, which then waits at the lock screen.
15. **Fail closed.** Where a rule is unclear, the stricter reading applies: an unknown origin, a missing setting, an unreadable log, an unparsable cap or a clock that runs backwards all lead to a refusal or an ask, never to an unattended send.

### Wire format

- **hello.** `{"id":..,"op":"hello","args":{"protocol":1,"origin":"integration","client":"corvus-studio","token":"<contents of integration.token>"}}`. The token file is `integration.token` in the folder of `control.sock`, mode 0600, rewritten each time tawk starts with the integration on and each time it is switched on, and removed when it is switched off or tawk quits. A wrong or missing token, or any other client name, answers `bad_token`; the integration being off answers `not_allowed` ("integration is off").
- **Refusals.** An operation off the allowlist answers `not_allowed`. Another account answers `not_found`. A send over a cap answers `rate_limited` with `retry_after` (seconds) and `scope` ("minute", "hour" or "day"). A send that waits is announced by the usual `approval` event; declining answers `declined`, no answer in time `timed_out`.
- **Events.** Messages and the events on the allowlist feed arrive in the usual shapes, marked with the account. A change of a contact's security code, or a new device on a contact's account, arrives as `{"evt":"security_change","chat":{"jid":".."},"kind":"..","at":<epoch seconds>}`.

<a id="Consequences"></a>

## Consequences

- The out-of-scope line and the boundary rule in INTENT name this ADR. No other integration can be added without a new record.
- A send that is refused or asked appears to the integration as an ordinary error with a reason, so the caller can pause or alert the owner.
- If tawk is locked after a restart, the studio sends nothing until the owner types the passphrase. That is accepted: the alternative is an unencrypted secret on disk.
- Cap counting reads the automation log on start, so the log is part of the safety design and its integration rows must stay for at least a day.
- The designated account must be a number used only for the studio. Personal accounts are unreachable from an integration session by construction, not by configuration.

<a id="Rejected options"></a>

## Rejected options

- **The official WhatsApp Cloud API.** It would need a business verification, per-message pricing and approved templates for first contact, and it gives up the existing linked-device number that clients already know. It also moves traffic to a third party.
- **Approving each send in the Agentic tab.** Safe, but it makes unattended replies impossible, which is the whole purpose of the studio number.
- **Treating the integration as `cli` with a flag.** Every existing `cli` branch would then need to be audited for the new case, and a mistake would grant approval-free sends. A separate origin fails closed.
- **Storing the passphrase for unattended unlock.** It would put the key to the encrypted database beside the database.
