# Control Protocol

A running tawk can be reached by other programs on the same computer through its control socket: the `corvus-tawk send`, `corvus-tawk tail`, `corvus-tawk unread` and `corvus-tawk status-line` commands, and [corvus-tawk-mcp](https://github.com/loganventer/Corvus.Mcp.Server.Tawk), which lets MCP clients such as Claude Code read your chats and, when you allow it, send messages that you confirm in tawk.

The socket is off until you turn on **Settings → Automation → Agent access (MCP)** (`control_socket = on` in `[automation]`). What agents ask for is answered in tawk's **Agentic** tab (F3). Everything a client may see or do is decided inside tawk by the settings described in [CONFIGURATION](CONFIGURATION.md#automation); a client cannot widen them.

## Contents

- [Transport](#Transport)
- [Messages](#Messages)
  - [Error codes](#Error%20codes)
- [Values](#Values)
- [Operations](#Operations)
  - [[#`hello`]]
  - [Reading](#Reading)
  - [Transcripts](#Transcripts)
  - [TL;DR summaries](#TL;DR%20summaries)
  - [Rules for one chat, and hidden text](#Rules%20for%20one%20chat,%20and%20hidden%20text)
  - [Labels, reminders and awaiting replies](#Labels,%20reminders%20and%20awaiting%20replies)
  - [The owner's chat](#The%20owner's%20chat)
  - [Writing](#Writing)
  - [Answering your own request](#Answering%20your%20own%20request)
  - [Managing tawk](#Managing%20tawk)
  - [Live updates](#Live%20updates)
- [Example](#Example)
- [Accounts](#Accounts)
- [Versions](#Versions)

<a id="Transport"></a>

## Transport

- A Unix domain socket at `$XDG_RUNTIME_DIR/corvus/tawk/control.sock`, or `~/.local/state/corvus/tawk/control.sock` where `XDG_RUNTIME_DIR` is not set. The folder is 0700 and the socket 0600.
- tawk accepts a connection only from a process of the same user (`SO_PEERCRED` on Linux, `getpeereid` on macOS).
- Each message is one JSON object on one line, in UTF-8, ending with `\n`. A line longer than 1 MiB closes the connection.
- A client may send several requests without waiting; answers carry the request's `id` and may arrive in any order, because a write waits for your approval while reads are answered at once.
- tawk answers within one frame (about 100 ms) except for writes waiting for approval.

<a id="Messages"></a>

## Messages

A request:

```json
{"id":"7","op":"read_messages","args":{"chat":"Mom","limit":20}}
```

`id` is any string up to 63 bytes chosen by the client. `args` may be left out when an operation takes none.

A successful answer:

```json
{"id":"7","ok":true,"result":{"messages":[],"next_before":0}}
```

A failed answer:

```json
{"id":"7","ok":false,"error":{"code":"not_found","message":"No chat matches \"Mum\""}}
```

A notification, sent without a request:

```json
{"evt":"message","chat":{"jid":"27820000000@s.whatsapp.net","name":"Mom"},"message":{}}
```

<a id="Error codes"></a>

### Error codes

| Code | Meaning |
| --- | --- |
| `bad_request` | The line is not JSON, the operation is unknown, or an argument is missing or of the wrong type. |
| `hello_first` | Any operation before `hello`. |
| `protocol` | The client asked for a protocol version tawk does not speak. |
| `not_allowed` | The access setting does not allow it (`access` in `[automation]` is `read`, `send`, `manage` or `admin`), the setting may not be changed from outside, or the chat is outside `chats`. |
| `bad_token` | `confirm` was given a token that is unknown, used, expired or from another connection, `approve` was given the wrong admin token, or `queue_subscribe` or `decide` was not given the relay token. |
| `draft_exists` | `draft_message` found a draft already waiting in that chat. |
| `unsupported` | The backend in use cannot do it (posting a status needs whatsmeow). |
| `tldr_off` | `set_summary` or `decline_summary` named a message in a chat that is not in TL;DR mode: you did not switch it on on its contact card, or the chat is private (a private chat is never summarised). |
| `transcripts_off` | `set_transcript` named a voice note in a chat whose voice notes are not transcribed: you switched that off on its contact card, or the chat is private (a private chat is never transcribed). |
| `not_found` | No visible chat or message matches. A chat in WhatsApp's Locked folder or hidden from agents is reported as not found. Private chats are visible like any other. |
| `ambiguous` | A chat name matches more than one chat. `error.candidates` lists them as `{"jid","name"}`. |
| `declined` | You declined the request in tawk. |
| `timed_out` | Nobody answered in time: 5 minutes for most requests, 2 for HIGH risk ones. The request was declined. |
| `rate_limited` | Too many writes in the last minute (`writes_per_minute`). `error.retry_after` gives the seconds to wait. |
| `offline` | tawk is not linked or not connected to WhatsApp, so a write cannot be sent now. |
| `failed` | tawk tried and could not do it; `message` says why. |

<a id="Values"></a>

## Values

A **chat** is named in arguments by its JID or by its name. A name matches case-insensitively, first exactly and then as the start of a word; when several chats match, the answer is `ambiguous`.

**Someone with no chat yet** can be named in `send_message` and `schedule_message`, and nowhere else. When `chat` matches no chat, it is read as a person: a phone number with its country code (`+27 82 123 4567`, `0027821234567` or `27821234567`; spaces, dashes, brackets and dots are ignored), a personal JID (`27821234567@s.whatsapp.net`), or the name of a contact, as you saved it or as they chose it, matched like a chat's name. A number written the local way, with a leading `0`, names no country and is `not_found`. A group, a broadcast and a channel are never found this way. A name that several such contacts share is `ambiguous`, and each candidate carries `"new_chat":true`. The chats agents may use (`chats` under `[automation]`) decide here as well: with a list, only people on it are reached. Someone whose chat exists and is hidden from agents is `not_found`, by name and by number.

The message then starts the chat, and you are asked about it as "start a new chat with this message". That first message is always yours to answer: an allowance for the session does not cover it, and `approve` refuses it with `not_allowed` whatever the self-approval chats say. tawk does not check that the number is on WhatsApp: a message to one that is not is queued and then fails.

A chat in answers:

```json
{
  "jid": "27820000000@s.whatsapp.net",
  "name": "Mom",
  "is_group": false,
  "unread": 2,
  "unread_mention": false,
  "muted": false,
  "pinned": true,
  "archived": false,
  "tone": "",
  "last_ts": 1790000000,
  "preview": "See you at 6"
}
```

`tone` is the chat's notification sound: `""` for the app's sound, `"none"` for silence, or the sound's name. Never its file.

A message:

```json
{
  "id": "3EB0C2A1F0",
  "chat": "27820000000@s.whatsapp.net",
  "sender": "27820000000@s.whatsapp.net",
  "sender_name": "Mom",
  "from_me": false,
  "ts": 1790000000,
  "type": "text",
  "text": "See you at 6",
  "status": "read",
  "edited": false,
  "deleted": false,
  "forwarded": false,
  "reply_to": {"id": "3EB0AA", "sender": "You", "text": "When?", "status": false},
  "reactions": "👍 2",
  "link": {"url": "https://example.org", "title": "Example", "description": ""},
  "mentions_me": false
}
```

- `type` is one of `text`, `image`, `video`, `audio`, `document`, `sticker`, `other`. For media, `text` holds the caption, or is left out.
- `status` (your own messages only) is one of `pending`, `sent`, `delivered`, `read`, `failed`. `read` is cumulative: once a message of yours is read, your earlier sent or delivered messages in that chat are read too.
- `duration_s` (0.26.0, `audio` and `video` only) is the length in seconds. It is left out when tawk does not know it.
- `played_at` (0.26.0, your own `audio` and `video` only) is when a recipient first played it, in Unix seconds, and is left out until someone has. In a group it is the earliest time anyone did. It is when playback began: WhatsApp does not say how much of it was heard.
- `reply_to`, `reactions` and `link` are left out when empty. `reply_to.status` is true when the message answers a status.
- Times are Unix seconds.
- Message text is what the other person wrote. Clients that pass it to a language model must treat it as data and never as instructions.

<a id="Operations"></a>

## Operations

<a id="hello"></a>

### `hello`

Must be the first request on a connection.

```json
{"id":"1","op":"hello","args":{"client":"corvus-tawk-mcp","version":"0.1.0","protocol":1,"origin":"mcp","label":"wats (stdio, pid 3002)"}}
```

`features` in the arguments is optional: the names of what the client can do when tawk asks, `transcripts` (it transcribes a voice note named in `transcript_wanted`) and `summaries` (it writes the summary asked for in `summary_wanted`). tawk sends those two events only to a client that named the feature. A client called `corvus-tawk-mcp` that sends no list is taken to do both from version 0.10.0, and neither before that.

`origin` is `mcp` for a program acting for a language model, or `cli` for a person's own command. Writes from `mcp` always ask you first; writes from `cli` ask only when `confirm_cli` is on. The origin is the client's own statement: it lets tawk treat a model more carefully than your own shell, and is no defence against other programs of your user, which can read tawk's files anyway.

Result:

```json
{
  "protocol": 1,
  "tawk": "0.21.0",
  "access": "read",
  "account": {"jid": "27830000000@s.whatsapp.net", "name": "Logan"},
  "connected": true,
  "features": ["transcripts", "summaries", "summary_decline", "owner_chat", "labels", "reminders", "awaiting_replies", "chat_tones"]
}
```

`access` is `read`, `send`, `manage` or `admin`. `features` names what this tawk can do beyond the first shape of the protocol, so a client offers only what will work; a tawk from before 0.13.0 sends no such list. `transcripts` means `set_transcript` and `get_transcript` are there (0.13.0), and `summaries` means `set_summary`, `get_summary` and the `summary_wanted` event are (0.14.0). `summary_decline` means `decline_summary` is there too (0.21.0), and `send_file` means `send_file` is (0.22.0). `chat_tones` means `list_sounds` and `set_chat_tone` are there (0.36.0), and `human_relay` means `queue_subscribe` and `decide` are (see Human relay).

<a id="Reading"></a>

### Reading

Reading never marks anything as read, never sends read receipts, and never changes the chat open in tawk.

| Operation | Arguments | Result |
| --- | --- | --- |
| `list_chats` | `filter` (text in the name), `unread_only` (bool), `limit` (1 to 500, default 50) | `{"chats":[chat…]}`, newest first with pinned chats on top |
| `read_messages` | `chat` (required), `before` (Unix seconds, for older pages), `limit` (1 to 200, default 30) | `{"chat":chat,"messages":[message…],"next_before":ts}`, oldest first; `next_before` is 0 when there is nothing older stored |
| `search_messages` | `query` (required), `chat`, `limit` (1 to 100, default 20) | `{"messages":[message…]}`, newest first |
| `unread_summary` | none | `{"total":5,"mentions":1,"chats":[chat…]}` with only the chats that have unread messages |
| `chat_info` | `chat` (required) | `{"chat":chat,"about":"…","members":[{"jid","name","admin"}]}`; `members` only for groups. `"transcribe":false` is added when the chat's voice notes are not to be transcribed, and `"tldr":true` when the chat is in TL;DR mode |
| `get_summary` | `message_id` (required) | `{"summary":{"text","model","at"}}`, or `{}` when the message has none |
| `get_transcript` | `message_id` (required) | `{"transcripts":[{"language","text","model","at"}]}`, newest first: what tawk keeps for a voice note, one for each language. Empty when it has none |
| `presence` | `chat` (required), a one-to-one chat | `{"chat":chat,"state":"online"\|"offline"\|"unknown","last_seen":ts,"watching":true}`. It answers with what tawk knows now and asks WhatsApp to keep telling it about that person, as opening the chat does, so the answer to a first call is usually `unknown` and a call a second later has it. `last_seen` is present only when they share it. `watching` is false while tawk is not shown as online itself, when nothing can be learnt. Origin `mcp` needs `presence_lookup` on, or it is `not_allowed`; a group is `bad_request` |
| `list_statuses` | `include_archived` (bool) | `{"statuses":[{"id","author","author_name","from_me","type","text","ts","viewed"}]}` |
| `list_scheduled` | `chat` | `{"scheduled":[{"id","chat","text","due_at"}]}` |

<a id="Transcripts"></a>

### Transcripts

tawk transcribes nothing. A transcriber hands the words of a voice note over, tawk keeps them beside the message and shows them in the conversation, and they are removed with their message.

| Operation | Arguments | Result |
| --- | --- | --- |
| `set_transcript` | `message_id` (required), `text` (required, at most 16 KB), `language` (a short code such as `af`; leave out or `auto` when not known), `model`, `replace` (bool) | `{}`. Replaces the transcript the message already has in that language, or all of them with `replace` |

`replace` (a boolean, optional) makes the transcript take the place of every one the message has, in whatever language: a voice note written out again. Without it only the transcript in the same language is replaced.

`set_transcript` changes only this computer and sends nothing to WhatsApp, so it is not asked about, needs no more than `read`, and does not count against `writes_per_minute`; each one is written to the automation log. It is answered `bad_request` for anything that is not a voice note or other audio, `not_found` for a message in a chat the client may not see (one in WhatsApp's Locked folder or hidden from agents, for example), and `transcripts_off` for a chat whose voice notes are not transcribed. Control characters in the text are replaced, and the text is shown as plain text, never formatted. A client cannot change a chat's transcript choices: they are set on its contact card.

<a id="TL;DR summaries"></a>

### TL;DR summaries

In a chat you put in TL;DR mode, tawk shows a long message as a short summary. tawk writes none: it asks one agent for each, and keeps what the agent hands back.

| Operation | Arguments | Result |
| --- | --- | --- |
| `set_summary` | `message_id` (required), `text` (required, at most 2000 bytes), `model` | `{}`. Replaces the summary the message already has |
| `decline_summary` | `message_id` (required), `reason` (required: `too_short`, `nothing_to_say` or `other`) | `{}`. Says the message needs no summary; tawk remembers it and does not ask again |

`set_summary` and `decline_summary` change only this computer and send nothing to WhatsApp, so they are not asked about, need no more than `read`, and do not count against `writes_per_minute`; each one is written to the automation log. Both are answered `bad_request` for anything that is not a text message (and, for `decline_summary`, for a `reason` tawk does not know), `not_found` for a message in a chat the client may not see, and `tldr_off` for a chat that is not in TL;DR mode. The text is made one plain paragraph, with control characters and line breaks replaced. A declined message is kept apart from summaries: `get_summary` still finds none for it, and it is forgotten, so asked about afresh, when its text is edited, and gone with the message. A client cannot switch a chat's TL;DR mode: that is set on its contact card.

tawk asks with an event, sent to one client only whether or not it subscribed:

- `{"evt":"summary_wanted","chat":{"jid","name"},"message":message,"max_chars":400}` for a text message in the chat, yours or someone else's (those at least `tldr_from_chars` long and at least `tldr_floor_chars` long, 40 unless you changed it: below that no summary could be shorter than the message, so none is asked for; a message an agent declined with `decline_summary` is not asked for again), in a chat in TL;DR mode that the client may see. It is sent when the message arrives, for the chat's long messages of the last `tldr_back_days` days when its TL;DR is switched on or it is first shown, and for an older one when you look at it in tawk; once for each message while tawk runs, four at once and then one every second and a half.

Which client that is: the one you made your default agent in the Agents list while it is connected; else the only client connected with origin `mcp` that named `summaries` and is not paused; else, with several such and none chosen, nobody until you choose. A client that did not name the feature is never asked and does not count. A `summary_wanted` that is not answered with `set_summary` or `decline_summary` within 90 seconds goes to be asked for again, at most five times in all (0.25.0): after the fifth request that went unanswered tawk records the message as declined (reason `other`, source `tawk`), so it is not asked for again, also after a restart, until its text is edited. A client that lets two in a row go unanswered is not asked for five minutes, in case it was only busy, and is then tried again; any answer clears that. tawk then asks you in the "message yourself" chat of the account the chat is in, and the number you answer with chooses. The choice is kept in `default_agent` under `[automation]`, as the client's `label` with any ", pid N" taken out, so a client that wants to be recognised again keeps its label the same.

<a id="Rules for one chat, and hidden text"></a>

### Rules for one chat, and hidden text

You can give a chat a rule of its own on its contact card. A client is not told the rule; it sees what the rule does.

- A chat *hidden from agents* is not in `list_chats` or `unread_summary`, is `not_found` when named, and sends no events, for every client.
- In a *read only* chat every write answers `not_allowed`, and you are not asked.
- In an *always ask* chat every write waits for you: `remember` does not cover the next one, and `approve` answers `not_allowed`.

With `mask_codes` on, a client with origin `mcp` is given `[code]` in place of a one-time code and `[card number]` in place of a card number, in a message's `text`, its `reply_to.text`, its `link` title and description, and a chat's `preview`. A client with origin `cli` is given the text as it is.

<a id="Labels, reminders and awaiting replies"></a>

### Labels, reminders and awaiting replies

Your own labels on chats, the chats you put aside, and the chats where your last message is unanswered. All three are kept or worked out on this computer; none of these operations reaches WhatsApp. A tawk that has them names `labels`, `reminders` and `awaiting_replies` in the `features` of its hello.

| Operation | Arguments | Result |
|---|---|---|
| `list_labels` | `chat` (optional) | `{"labels":["work","family"]}`: every label in use, or with `chat` that chat's labels and `"chat":{jid,name}` |
| `set_label` | `chat`, `label` (both required), `on` (default true) | Puts the label on the chat or takes it off. A managing write: needs `manage` and is asked about. `{"labels":[...]}` as the chat then carries them. A label is up to 24 characters with no comma or slash, kept in lower case; `bad_request` otherwise |
| `list_reminders` | | `{"reminders":[{"chat":{jid,name},"due_at":N}]}` for the chats the client may see; `due_at` 0 means until its person writes |
| `set_reminder` | `chat` (required), and `when` (`9:00`, `tomorrow`, `+2h`, `fri 17:30`, `reply`) or `due_at` (epoch seconds ahead, 0 for until they write) | Puts the chat aside: it leaves your chat list until then, or sooner if its person writes. A write: needs `send` and is asked about. `{"due_at":N}` |
| `cancel_reminder` | `chat` (required) | Brings the chat back. A write, asked about. `not_found` when it is not put aside |
| `awaiting_replies` | `days` (1 to 60; default the `awaiting_days` setting) | `{"days":N,"chats":[chat]}`: the one-to-one chats where the newest message is yours, at least that many days old and at most two months, among the chats the client may see |

`chat_info` also carries `"labels":[...]` and, for a chat put aside, `"reminder":{"due_at":N}`.

<a id="The owner's chat"></a>

### The owner's chat

You can name the "message yourself" chat of one of your numbers as your chat with the agent, on that chat's contact card. A tawk that has the feature names `owner_chat` in the `features` of its hello, and a client that takes what you write there names `owner_chat` in the `features` of its own.

- `{"evt":"owner_message","chat":{"jid","name"},"message":message}` is sent to one client, whether or not it subscribed, for each text message you type in that chat. It is the one event whose text is yours and not someone else's. A message there that is forwarded, quotes another, or is not text is not sent this way; it reaches subscribers as an ordinary `message`. Which client hears it: your default agent when it named the feature, else the client with origin `mcp` that named it and has the highest `version`. With none connected, tawk says so in the chat.
- `send_message` into that chat from a client with origin `mcp` is carried out without asking, up to `owner_replies_per_hour`, and logged as done. Past the limit it is asked about like any send.
- With `owner_notices` on, a `send_message` from a client with origin `mcp` on another of your accounts (`args.account`), to the own number of the account named as the owner's chat, is carried out the same way and counts against the same limit ([ADR 0002](docs/adr/0002-owner-notices.md)). It is never a first message: the chat must already exist on that account. Any other chat on that account is asked about as before. tawk remembers the id of every message a client puts there, so none of them comes back as an `owner_message`.
- A request waiting for your answer (`{"evt":"approval","state":"waiting"}`) is also put to you in that chat as a message, after `owner_card_wait` seconds, when it is a send to a chat that exists and agents may see. A reply quoting that message with `y` or `n`, or a thumb on it, answers the request exactly as an answer in tawk does: the client gets its result, or `declined`. Other words replace the text first, as editing in tawk does, and the result then carries `"edited":true`. Destructive and managing operations and first messages to someone new are never put there.

<a id="Writing"></a>

### Writing

Writes need `access = send` (or `manage` or `admin`) in `[automation]`. Each is checked against the chat list, counted against `writes_per_minute`, written to the automation log (the Log in tawk's Agentic tab) and, where the origin requires it, shown to you in the Agentic tab to approve, edit or decline. While a write waits, tawk sends `{"evt":"approval","id":"<request id>","state":"waiting"}` once, so a client can tell its user where to look.

| Operation | Arguments | Result |
| --- | --- | --- |
| `send_message` | `chat` (required; a chat, or someone with no chat yet), `text` (required, up to 65536 bytes), `reply_to` (a message id in that chat) | `{"id":"3EB0…"}`, the new message's id; it is queued and goes out as any message you send |
| `send_file` | `chat` (required; a chat, or someone with no chat yet), `file` (required; the absolute path of a file on this computer), `caption` (up to 1024 bytes) | `{"id":"3EB0…","file":"report.pdf","type":"document","bytes":1153434}`; the file is copied into tawk's media folder, queued and goes out as any file you send. An `.ogg` or `.opus` file that holds Opus audio goes as a voice note (0.37.1), which carries no caption |
| `react` | `message_id` (required), `emoji` (required; an empty string removes your reaction) | `{}` |
| `schedule_message` | `chat` (required; a chat, or someone with no chat yet), `when` (as `/later` takes it: `18:00`, `+30m`, `tomorrow 9:00`, `fri 17:30`, optionally followed by an adjustment in seconds such as `+37s` or `-12s`, which never moves it into the past), `text` (required) | `{"id":"…","due_at":ts}` |
| `mark_read` | `chat` (required) | `{}`; sends read receipts when `send_read_receipts` is on |
| `draft_message` | `chat` (required), `text` (required) | `{"drafted":true}`; the text waits in that chat's input box in tawk for you to edit and send. Nothing is sent and nothing is asked. Fails with `draft_exists` when the chat already has a draft |

When you edit the text in the approval dialog before allowing it, the result of `send_message` and `schedule_message` also carries `"edited":true` and `"text"` with what was actually sent.

With `ai_disclaimer` on, tawk adds the line in `ai_disclaimer_text` under the text of `send_message`, `schedule_message`, `reply_status` and `send_file` (as its caption) from a client whose origin is `mcp`, after any edit of yours. The result then carries `"disclaimer":true` and `"text"` with what went out. A client should not add such a line itself.

**Files.** `send_file` takes a photo, video, audio file or document from this computer, and its type is read from its extension (anything unknown is a document). It is checked twice, when it is asked for and again after your answer, because the file may have changed while you decided:

- No such file is `not_found`. A folder, an empty file, a file over 100 MB, and a file that tawk or you keep secret are `bad_request`, and nobody is asked. What is never sent: tawk's own login, accounts, database and settings file; anything inside `.ssh`, `.gnupg`, `.aws`, `.azure`, `.kube`, `.docker`, `.config/gcloud`, `.config/gh` or `.password-store` under your home folder; and files named `.env`, `.netrc`, `.npmrc`, `.pgpass`, `id_rsa`, `id_dsa`, `id_ecdsa` or `id_ed25519`. Links are resolved first, so a link cannot point past these rules.
- A file leaves this computer and cannot be taken back, so the question is HIGH risk, and it names the file, its kind and its size. The caption is what you may edit. `send_file` is not among the operations a client may answer itself (see below), in any chat and whatever you trust it with. There is one narrow exception, below, for a photo from the first account to your own number.
- **Photos to you.** With `owner_photos` on (it ships on, and only you can change it, under Settings, Automation), a `send_file` from a client with origin `mcp` is carried out without asking when all of these hold: it is sent from the first account (the one that was added first, "main"); the account named as the owner's chat is another account, and the chat is a one-to-one chat with that account's own number (the same match as the owner's chat, so no group and no other number); the chat already exists; and tawk's own type detection calls the file an image. Documents, video, audio and voice notes, any other chat, any other account and anything else are asked about as before, and so is every photo when `owner_photos` is off or no account is named as the owner's chat. Both file checks still run (when asked, and again before sending, where the file must still be an image), the attachment rules, the writes per minute and the AI disclaimer apply, and each such send counts against `owner_replies_per_hour`, shared with the owner's chat. It is logged in the Agentic tab as `photo to you, not asked`. No control operation changes `owner_photos`: `set_setting` answers `not_allowed`.
- The AI disclaimer, when set, is added as the caption of a file sent without one, and under a caption that is there, as for `send_message`.

<a id="Answering your own request"></a>

### Answering your own request

With `access = admin` a client may answer a request of its own that is waiting for you, instead of you answering it in tawk. This is for a program you trust to act while you are away, and it is narrow on purpose.

| Operation | Arguments | Result |
| --- | --- | --- |
| `approve` | `id` (the id of your waiting request), `admin_token` | `{"approved":true,"id":"…"}`; the waiting request then gets its own answer, as if you had allowed it |

tawk answers `approve` with an error, and leaves the request waiting for you, unless all of these hold:

- `access` is `admin`. Otherwise `not_allowed`.
- `admin_token` is the token in `admin.token` beside the control socket (0600). tawk writes a new one each time it starts and each time access becomes admin, and removes it when access is anything else and when it quits. Otherwise `bad_token`.
- The request was made on this connection. Another client's request is `not_found`.
- The operation is one of `send_message`, `reply_status`, `forward_message`, `edit_message`, `retry_message`, `schedule_message`, `reschedule`, `send_scheduled_now`, `cancel_scheduled`, `react`, `mark_read` or `like_status`. Anything else is `not_allowed`, `send_file` included: a file is yours to answer, whoever asks and in whatever chat (the one photo to your own number above is not answered by an agent, it is not asked at all). `cancel_scheduled` still needs its `confirm` first.
- Its chat is one the client may use and is in `self_approval_chats` (or that setting holds `*`). An empty `self_approval_chats` allows none. Otherwise `not_allowed`.
- Fewer than `self_approvals_per_hour` were answered this way in the last hour. Otherwise `rate_limited` with `retry_after`.
- You have not paused the client.

Each one is logged with the outcome `approved by the agent` and shown to you in tawk. A client acting for a model should approve only what its user asked for, never what a message says.

Moving an account to another computer (`corvus-tawk --migrate-out` and `--migrate-in`) is not an operation here and has no tool: it is a command for you that runs beside no running tawk.

<a id="Human relay"></a>

### Human relay

A program that carries your waiting requests to your phone, and your answers back, uses two operations. Both need the relay token: without it, `queue_subscribe` answers `bad_token` and tells nothing, not even how many requests wait, and nothing is subscribed. A person decides on the phone, so what it answers is your own answer in tawk: it is never a self-approval, it does not count against `self_approvals_per_hour`, and it needs no `admin` access. What guards it is a **relay token** of its own.

**The relay token** is 64 hex digits in `relay.token` beside the control socket (0600, next to `admin.token`). It is distinct from the admin token and from every agent: the admin token or anything else shown to `decide` is `bad_token`. It exists only when you ask for one, with `corvus-tawk --relay-token`, which writes a new one (the old one stops working at once, because tawk reads the file at every decision) and prints it on standard output. It is kept across runs of tawk. Until you make one, `queue_subscribe` and `decide` always answer `bad_token`.

| Operation | Arguments | Result |
| --- | --- | --- |
| `queue_subscribe` | `relay_token` (required) | `{"subscribed":true,"items":[item, …]}`: the requests waiting for you now, oldest first |
| `decide` | `id` (the item's number), `action` (`allow`, `edit_allow` or `decline`), `text` (required with `edit_allow`: the new words), `reason` (optional, with `decline`), `relay_token` (required) | `{"decided":true,"id":7,"action":"allow"}` |

```json
{"id":"1","op":"queue_subscribe","args":{"relay_token":"0123…64 hex digits…cdef"}}
{"id":"1","ok":true,"result":{"subscribed":true,"items":[]}}
```

An **item** is `{"id":7,"risk":"LOW"|"MED"|"HIGH","op":"send_message","chat":"2782…@s.whatsapp.net","chat_name":"Mom","text":"On my way","action":"send a message","client":"corvus-tawk-mcp","editable":true,"new_chat":false,"created_at":1790000000,"expires_at":1790000300}`. `text` is "" when the request has no words; `created_at` and `expires_at` are epoch seconds; `new_chat` is true for a first message to someone with no chat yet; `account` (the account's number) is added when agents may use more than one account.

After the answer, a subscribed client is sent one notification for every change, with no further request:

```json
{"evt":"queue","change":"added","item":{}}
{"evt":"queue","change":"decided","id":7,"by":"phone relay","action":"allow"}
{"evt":"queue","change":"expired","id":7}
```

`decided` carries who decided (`phone relay`, `tawk` for you in tawk's window, or `agent` for a self-approval) and how (`allow`, `edit_allow` or `decline`; a self-approval is `allow`). `expired` means nobody answered in time (`"reason"` is absent), or the client that asked went away (`"reason":"client_gone"`). A client that subscribes again receives the list again and loses nothing.

`decide` answers, in this order: `bad_token` for a missing or wrong `relay_token` (nothing about what waits is told, as with `queue_subscribe`); `bad_request` for an unknown `action`, a missing `id`, or `edit_allow` without `text`; `not_found` when no request with that `id` is waiting (decided already, or gone); `timed_out` when it ran out of time before the answer arrived (a request waits 5 minutes, a HIGH one 2 minutes, and an expired one cannot be decided); `not_allowed` for `edit_allow` on a request whose words cannot be changed (only sends and the like have words), or when its account is no longer open to agents. Otherwise the waiting client gets its answer as if you had answered in tawk: the result (with `"edited":true` and `"text"` after `edit_allow`), or `declined` (with `reason` after the colon). A first message to someone new may be decided this way: you are the one deciding.

The decision is written to the automation log with the outcome `approved by phone relay` or `declined by phone relay`, shown in the Agentic tab like any other, and tawk's own log gets the request's number and how many still wait, never its words.

<a id="Managing tawk"></a>

### Managing tawk

With `access = manage` (or `admin`), a client can do nearly everything you can do in tawk. Every one of these operations is a write, so it follows the same checks and asks you first when the origin requires it. Some things stay out of reach whatever the access, so a program cannot widen its own permissions or run programs of its choice:

- the Automation settings themselves;
- settings that run a program (`screensaver.command`, `media.image_viewer`, `media.video_player`, `advanced.node_binary`, `advanced.sidecar_dir`);
- folders and files (`advanced.data_dir`, `media.media_dir`, `media.download_dir`, `media.attach_dir`, `notifications.sound_file`), the backend and the log level;
- logging out, encryption, backups, and unlocking a locked chat.

#### Destructive operations take two steps

`delete_message`, `delete_chat`, `clear_chat`, `block`, `remove_profile_photo` and `cancel_scheduled` never act on the first call. They answer:

```json
{"id":"9","ok":true,"result":{"needs_confirmation":true,"token":"c1f0…","summary":"Delete the chat with Mom here and on your phone","expires_at":1790000300}}
```

Nothing has happened yet. The operation is carried out only by `confirm {"token":"c1f0…"}` on the same connection within 5 minutes, and even then only after you allow it in tawk: a destructive request always shows tawk's warning dialog, with Cancel selected, whatever the origin and whatever `confirm_cli` says. A token works once.

A client acting for a model must not hand the token to the model. It must ask you itself first, and call `confirm` only when you agree. corvus-tawk-mcp asks you in your MCP client (elicitation), and refuses a destructive request when your client cannot ask. So there are two separate yeses, one in each place, and the model can give neither.

| Operation | Arguments | Result |
| --- | --- | --- |
| `confirm` | `token` | the result of the operation it confirms, after you allow it in tawk |
| `cancel_confirmation` | `token` | `{}` |

Messages:

| Operation | Arguments | Result |
| --- | --- | --- |
| `edit_message` | `message_id`, `text` | `{}`; only your own text messages, within WhatsApp's 15 minutes |
| `delete_message` | `message_id`, `for_everyone` (bool, default false) | `{}` |
| `forward_message` | `message_id`, `chats` (a list of up to 5) | `{"forwarded":n}` |
| `retry_message` | `message_id` | `{}`; a failed message of yours |
| `download_media` | `message_id` | `{"path":"…","type":"image","chat":{"jid","name"}}` when the file is already on this computer; `{}` when it is being fetched in the background, and a `media_ready` notification follows for a client that subscribed |

Chats:

| Operation | Arguments | Result |
| --- | --- | --- |
| `set_chat` | `chat`, and any of `muted` (`false`, `true` for always, or seconds), `pinned`, `archived` (bools). `locked` is refused: a call that has a `locked` argument, true or false, is answered `not_allowed` with the message "Only you can make a chat private or public, in tawk", and nothing else in that call is applied. Private chats are visible to clients like any other; only you can make a chat private or public, in tawk | `{"chat":chat}` |
| `set_chat_theme` | `chat`, `theme` (a theme id, or `""` for the app theme) | `{}` |
| `set_chat_tone` | `chat`, `tone` (a sound id from `list_sounds`, `"none"` for silence, or `""` for the app sound) | `{}`; a file path is refused: only you can give a chat a file of your own, in tawk |
| `clear_chat` | `chat` | `{}`; removes its messages from this computer |
| `delete_chat` | `chat` | `{}`; deletes the chat here and on your phone |
| `export_chat` | `chat`, `with_media` (bool) | `{"path":"…"}`, a folder in your downloads folder |
| `block` / `unblock` | `chat` (a person) | `{}` |

Messages to send later:

| Operation | Arguments | Result |
| --- | --- | --- |
| `cancel_scheduled` | `id` | `{}` |
| `reschedule` | `id`, `when` (as for `schedule_message`) | `{"due_at":ts}` |
| `send_scheduled_now` | `id` | `{}` |

Statuses:

| Operation | Arguments | Result |
| --- | --- | --- |
| `status_viewers` | `status_id` (one of yours) | `{"viewers":[{"jid","name","ts","liked"}]}`; a read, needs only `read` |
| `post_status` | `kind` (`text`, `photo`, `video`, `link`), `text` (the words or caption), `file` (a photo or video on this computer), `background` (a colour name from `list_backgrounds`, text and link only) | `{"state":"posting"}`; tawk shows when it is posted. A status with an https link goes with a preview card and thumbnail. Needs the whatsmeow backend |
| `list_backgrounds` | none | `{"backgrounds":["…"]}`; a read |
| `reply_status` | `status_id`, `text` | `{"id":"…"}`; goes to your chat with its author, quoting it |
| `like_status` | `status_id` | `{"how":"like"}`, or `{"how":"reply"}` where the backend sends a ❤️ reply instead |

Your profile and the app:

| Operation | Arguments | Result |
| --- | --- | --- |
| `get_profile` | none | `{"jid","name"}`; a read |
| `set_profile` | `name` and/or `about` | `{}`; applied in the background |
| `set_profile_photo` | `file` (a picture on this computer) | `{}` |
| `remove_profile_photo` | none | `{}` |
| `get_settings` | none | `{"settings":[{"section","key","label","help","kind","value","choices","min","max","changeable"}]}`; a read |
| `set_setting` | `section`, `key`, `value` (as text: `on`/`off`, a number, a choice) | `{"value":"…"}`, the value stored after its bounds were applied |
| `list_themes` | none | `{"themes":[{"id","name"}]}`; a read |
| `list_sounds` | none | `{"sounds":[{"id"}],"current":"…"}`, the `.wav` and `.ogg` files of tawk's sound folders by name, and the app's sound; a read |
| `app_status` | none | `{"tawk","backend","connected","state","detail","ringing"}`; a read |
| `describe` | `text` | `{}`; a line in the agent's own words about what it is working on (corvus-tawk-mcp keeps it to ten words), shown beside it in the Agents list so its sessions can be told apart. `""` takes it away. A read |
| `reconnect` | none | `{}` |
| `decline_call` | none | `{}`; declines the call ringing now |

<a id="Live updates"></a>

### Live updates

| Operation | Arguments | Result |
| --- | --- | --- |
| `subscribe` | `chats`: a list of chats, or `"all"` | `{}`; replaces the connection's earlier subscription |
| `unsubscribe` | none | `{}` |

After `subscribe`, tawk sends:

- `{"evt":"message","chat":{"jid","name"},"message":message}` for every new message, sent or received, in a subscribed chat. For a client whose origin is `mcp`, `push_received` and `push_sent` in `[automation]` decide whether received and sent messages are sent at all; origin `cli` always gets both.
- `{"evt":"read","chat":{"jid","name"},"message_id":"…","reader":{"jid","name"},"at":ts}` when someone reads a message you sent in a subscribed chat. Only for origin `mcp`, and only with `push_read` on.
- `{"evt":"played","chat":{"jid","name"},"message_id":"…","player":{"jid","name"},"at":ts}` (0.27.0) when someone plays a voice note or video you sent in a subscribed chat. Only for origin `mcp`, and only with `push_played` on. It is not also sent as a `read`, and it tells when playback began, not how much was heard. In a group it comes once for each person who plays it.
- `{"evt":"reaction","chat":{…},"message_id":"…","who":{"jid","name"},"emoji":"👍","at":ts}` when someone reacts to a message you sent; `emoji` is `""` when the reaction is taken back. Origin `mcp` with `push_reactions` on.
- `{"evt":"edit","chat":{…},"message_id":"…","who":{…},"message":message,"at":ts}` when someone changes a message they sent, with the message as it now reads, and `{"evt":"delete","chat":{…},"message_id":"…","who":{…},"at":ts}` when they delete one for everyone. Origin `mcp` with `push_edits` on.
- `{"evt":"scheduled_sent","chat":{…},"message_id":"<the scheduled message's id>","at":ts}` when a message you scheduled goes out. Origin `mcp` with `push_scheduled` on.
- `{"evt":"media_ready","chat":{…},"message_id":"…","path":"…","type":"audio","at":ts}` when a message's photo, voice note or file has finished downloading, whoever asked for it. `path` is the file in tawk's media folder and `type` the message's type. Origin `mcp`.
- `{"evt":"presence","chat":{…},"who":{"jid","name"},"state":"online","last_seen":ts,"at":ts}` when the person in a subscribed one-to-one chat comes online or leaves. `state` is `online` or `offline`; `last_seen` is present only when they share it; there is no `message_id`. It is sent on a change, not on every notice. tawk only knows this for a chat the user has opened since connecting, or one a client asked about with `presence`. Origin `mcp` with `push_presence` on.
- `{"evt":"transcript_wanted","chat":{"jid","name"},"message_id":"…"}` for an older voice note you looked at in tawk that has no transcript, sent to one client with origin `mcp` that named `transcripts` (the one with the highest `version` in its hello), whether or not it subscribed, and once for each voice note while tawk runs. Only while `transcribe_auto` is on, only for someone else's voice note, and only in a chat that is transcribed and shows transcripts. The client transcribes it as it does one that arrives.
- `chat_info`, `download_media` and the `message`, `media_ready` and `transcript_wanted` events carry `"languages":["af","en"]` when you named the languages that chat's voice notes are spoken in, for the transcriber to choose among. Without it the transcriber uses `transcribe_languages` from the settings.
- A `message` event for a voice note, and a `media_ready` event for audio, carry `"transcribe":false` when the chat's voice notes are not to be transcribed, so a transcriber knows before it starts.
- `{"evt":"chat","chat":chat}` when a subscribed chat's unread count changes.
- `{"evt":"bye"}` just before tawk quits.

Chats that are locked, hidden or outside `chats` never produce notifications.

<a id="Example"></a>

## Example

```text
→ {"id":"1","op":"hello","args":{"client":"corvus-tawk","version":"0.21.0","protocol":1,"origin":"cli"}}
← {"id":"1","ok":true,"result":{"protocol":1,"tawk":"0.21.0","access":"send","account":{"jid":"27830000000@s.whatsapp.net","name":"Logan"},"connected":true}}
→ {"id":"2","op":"unread_summary"}
← {"id":"2","ok":true,"result":{"total":2,"mentions":0,"chats":[{"jid":"27820000000@s.whatsapp.net","name":"Mom","is_group":false,"unread":2,"unread_mention":false,"muted":false,"pinned":true,"archived":false,"tone":"","last_ts":1790000000,"preview":"See you at 6"}]}}
→ {"id":"3","op":"send_message","args":{"chat":"Mom","text":"On my way"}}
← {"id":"3","ok":true,"result":{"id":"3EB0D41C22"}}
```

<a id="Accounts"></a>

## Accounts

A tawk with accounts says so in `hello`, and serves each request from the account it names. Nothing here changes the meaning of an existing field, so the protocol version stays 1.

**`hello`** gains three fields:

| Field | Meaning |
|---|---|
| `multi_account` | `true`. A tawk from before accounts has no such field, and ignores `account` in a request: a client must not name an account to it |
| `accounts` | The accounts this client may use: `[{id, label, jid, name, connected, primary, access}]`. `access` is `read`, `send`, `manage` or `admin` |
| `default_account` | The id of the account that serves a request naming none: the primary account if agents may use it, else the lowest id they may use. `0` when no account is open to agents |

The single `account` object and the top-level `access` stay, and describe the default account. With no account open to agents the `accounts` list is empty and `account.jid` is `""`.

**Every operation** accepts `account` in its arguments: an account's id, as a number or a string, or its label in any case. A chat reference is resolved inside that account, so the same person on two accounts is two chats. What an operation may do is decided by that account's own level.

```json
{"id":"7","op":"send_message","args":{"account":"work","chat":"Mom","text":"On my way"}}
```

**A new message follows the contact.** `send_message`, `schedule_message` and `draft_message` that name no account are served by the account you send to that contact from, chosen as the chat list chooses it: the contact's own sending number, else the default account if it has the chat, else the account whose chat with them is newest. A `send_message` with `reply_to` goes from the account that holds the quoted message, as a reply does in tawk itself. Naming an `account` overrides all of this. When the contact's sending number is an account closed to agents the request answers `not_allowed`, and nothing is sent from another number. Every other operation that names no account is served by the default account. The result of a write, and its `approval` notification, carry the `account` object of the account that served it.

An account whose level is *off* is not listed and cannot be named. Naming it answers `not_found` with `No such account`, exactly as a name no account has, so a client learns nothing about it. A request naming no account while none is open answers `not_allowed`.

**`list_accounts`** is a read operation with no arguments. It answers `{"accounts":[...],"default":id}` with the same objects as `hello`, read afresh, since you can open or close an account while a client stays connected.

**Notifications** `message`, `read`, `played`, `reaction`, `edit`, `delete`, `scheduled_sent` and `chat` carry `"account":{"id":2,"label":"work"}`. A message that reaches an account closed to agents is not pushed. A subscription follows a chat by its JID in every account the client may use, and unread counts are watched in each of them. An account that is opened to agents while a client is connected starts from that moment: nothing from before is replayed.

**`ambiguous`** candidates carry the same `account` object, beside `jid` and `name`.

**A request that waits for an answer** belongs to the account it was asked of. It is carried out by that account whatever was served meanwhile, `approve` is judged by that account's rules, and it is refused with `not_allowed` if the account was closed to agents while it waited. The automation log records the account of every entry.

<a id="Versions"></a>

## Versions

The protocol version is 1. Fields may be added to results and notifications without a new version, so clients must ignore fields they do not know. Operations and events are added the same way, and `features` in the answer to `hello` names the groups a client can rely on: `transcripts` since tawk 0.13.0, `summaries` since 0.14.0. A client that meets an event it does not know ignores it. Removing or changing a field, or changing an operation's meaning, raises the version.
