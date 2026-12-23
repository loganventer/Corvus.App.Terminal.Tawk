# ADR 0003: Photos from main to the owner

## Contents

- [Status](#Status)
- [Context](#Context)
- [Decision](#Decision)
- [Consequences](#Consequences)

<a id="Status"></a>

## Status

Accepted on 2026-12-23, decided with the owner. Amends the lines in [INTENT](../../INTENT.md) and [ADR 0002](0002-owner-notices.md) that say an agent never sends a file unasked.

<a id="Context"></a>

## Context

The owner runs several numbers in one tawk. One is his own, named as the owner's chat. Another, "main", is the AI's number. An agent that has made a picture for him, such as a chart or a screenshot, has to wait for him in the Agentic tab to send it to himself, which adds only delay, since the photo goes to nobody else.

<a id="Decision"></a>

## Decision

A `send_file` from a client with origin `mcp` goes out without asking when all of these hold:

1. **Switched on by the owner.** The setting `owner_photos` under Automation ships on, by the owner's explicit choice. Like every Automation setting, it cannot be changed over the socket, and no control operation, MCP tool or agent can change it.
2. **From main only.** The sending account is the first account.
3. **To the owner only.** The chat is a one-to-one chat with the own number of the account named as the owner's chat, matched as the owner's chat is (`self_chat_rule`). The number is read from tawk's own account data, never written into the code. With no account named as the owner's chat, nothing goes unasked.
4. **Photos only.** tawk's own type detection calls the file an image. Documents, video, audio and voice notes still ask.
5. **Never a first message.** The chat must already exist on the sending account.

Everything else stays: the file is checked when asked and again before sending (and must still be a photo then), the attachment rules, the writes per minute, the hourly owner limit, the AI disclaimer, and the automation log, which records the send as `photo to you, not asked`.

<a id="Consequences"></a>

## Consequences

- A steered agent on main can send the owner photos, within the hourly limit, and nobody else. Photos of anything the attachment rules allow, so a screenshot of a file it can read could reach only the owner's own phone.
- Nothing changes for any other file type, chat or account, and the owner can switch it off in Settings.
