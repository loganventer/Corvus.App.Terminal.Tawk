# ADR 0002: Owner notices from another account

## Contents

- [Status](#Status)
- [Context](#Context)
- [Decision](#Decision)
- [Consequences](#Consequences)

<a id="Status"></a>

## Status

Accepted on 2026-12-11, decided with the owner. Amends the line in [INTENT](../../INTENT.md) on where an agent sends without being asked.

<a id="Context"></a>

## Context

The owner runs several numbers in one tawk. One is his own, named as the owner's chat. Another, "main", is the AI's number. Programs that watch things for him, such as an alert that he crossed a limit he set himself, need to tell him on WhatsApp from the AI's number, while he is away from the terminal.

Today every such send waits for him in the Agentic tab:

- The owner's chat covers only an account's own "message yourself" chat.
- Admin self-approval would hand a program the admin token, which also approves its sends in every other listed chat.

The message is to the owner alone, so asking him to approve a message to himself adds nothing but delay.

<a id="Decision"></a>

## Decision

A plain `send_message` from a client with origin `mcp`, on another of the owner's accounts, to the own number of the account named as the owner's chat, is an owner reply:

1. **Switched on by the owner.** The setting `owner_notices` under Automation is off by default. Like every Automation setting, it cannot be changed over the socket.
2. **Only to the owner.** The chat must be a one-to-one chat with the owner's own number, matched as the owner's chat is (`self_chat_rule`). Groups and every other number keep their approval.
3. **Not from the owner's own account.** There the owner's chat already applies.
4. **Only a plain message.** Only the operations the owner's chat allows (`owner_reply_rule`), never a file and never anything destructive.
5. **Never a first message.** The chat must already exist on the sending account.
6. **Same limit.** Each send counts against `owner_replies_per_hour`, shared with the owner's chat. Past the limit it waits like any send.
7. **Logged.** Each send is recorded as done in the Agentic tab, as an owner's-chat answer is.

The owner's number is read from the running owner account, or from the roster when that account is not running.

<a id="Consequences"></a>

## Consequences

- A program on the AI's number can tell the owner something without a token or an approval relay. It needs only `owner_notices` and an existing chat with him.
- A steered agent on that account can send the owner unwanted messages within the hourly limit, and nobody else. That is the same exposure the owner's chat already accepts.
- Nothing changes for any other chat, account or operation, and nothing changes while `owner_notices` is off.
