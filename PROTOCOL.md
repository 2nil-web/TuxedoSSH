# TuxedoSSH for PC — TuxedoUI protocol v1 implementation profile

**English** · [Français](PROTOCOL.fr.md)

> **Normative specification:** [TuxedoUI protocol — version 1](https://github.com/2nil-web/TuxedoUIProtocol/blob/master/PROTOCOL.md) ([Français](https://github.com/2nil-web/TuxedoUIProtocol/blob/master/PROTOCOL.fr.md) · [Español](https://github.com/2nil-web/TuxedoUIProtocol/blob/master/PROTOCOL.es.md)). Local copy: `../00-TuxedoUIProtocol/PROTOCOL.md`.
>
> This document is **not normative**. It describes the subset implemented by TuxedoSSH for PC and names, for each point, the section(s) of the reference it is based on. Where the two disagree, the reference specification prevails.

In reference terms (§0), TuxedoSSH for PC is a **Tuxedo engine**: it parses, validates minimally, renders and dispatches events. The server-side script that emits documents is the **requester**. This engine implements only the optional terminal-stream binding (§1.1) over SSH; strict JSON is the base format and JSON5 input is opt-in (§1.3).

The core partially covers **Level A (“Static”)** of the reference [conformance levels](https://github.com/2nil-web/TuxedoUIProtocol/blob/master/README.md#conformance-levels), with the gaps listed in §8. Levels B, C and D are not implemented, are not claimed, and no conformance harness is provided yet (reference §9).

---

## 1. Transport and framing (reference §§1, 1.1, 1.3)

The transports and framings described in the reference are indicative and not exhaustive: an implementer MAY specify another transport or framing, provided its operation is documented and the declared document and reply formats are preserved (§1). TuxedoSSH for PC implements one binding: documents are OSC blocks in the SSH output stream and replies are written to that session. The *Interpreted* / *Raw* views are client UI details, not protocol rules.

```text
ESC ] 7770 ; <payload> BEL          ESC = 0x1B, BEL = 0x07
ESC ] 7770 ; <payload> ESC \        the ST terminator is also accepted
```

- OSC (Operating System Command) is a general terminal control sequence; `7770` is an application-specific identifier for this optional binding, not a product-specific format.
- `<payload>` MUST be a UTF-8 object: strict JSON by default, or JSON5 when explicitly enabled (§1.1). It MUST NOT contain raw `BEL` or `ESC`; in JSON these are `\u0007` and `\u001b`, and line breaks are `\n`. Current limitation: a raw `ESC` not followed by `\` is appended to the payload instead of terminating the block (§8).
- Maximum block size: **1 MiB**; oversized blocks are ignored and reported as a local diagnostic. The stream may be split anywhere between two reads; fragments are reassembled (§1.1).
- Invalid document data is not silently dropped: a diagnostic shows the cause and a beginning of the faulty text (§1.1).
- **Strict JSON is the base data format and the default, for documents and replies** (§1.3). JSON5 input is enabled globally in **Settings**, per profile (tri-state: use general setting / enable / strict), or for one launch with `--json5` / `--no-json5`. It accepts comments, trailing commas, unquoted keys, single quotes, hexadecimal / signed / leading-dot numbers, `Infinity`, `NaN` and extended escapes; ES6 `\u{...}` escapes are rejected. HJSON is not implemented. The enabled dialect is therefore documented explicitly, as §1.3 requires.
- Replies are strict JSON objects, one per line. No `replyFormat` is announced; by §1.3 and §7 this means the strict JSON default applies.

## 2. Document (reference §§2.1, 2.2, 2.3)

```json
{
  "v": 1,
  "spec": "tuxedo-ui/1",
  "id": "menu",
  "title": "Main menu",
  "mode": "replace",
  "reset": false,
  "widgets": []
}
```

`v` is informational (§2.1). `spec` is the optional specification identifier defined in §2.1; it MAY be present and is otherwise ignored like any unknown field. This build does not emit it yet.

| Field | Status in this implementation | Reference |
|---|---|---|
| `id` (default `"main"`) | Implemented; reusing an id updates the screen | §2.1, §2.2 |
| `title`, `icon` | Implemented: omitted = keep, `null` = remove; icon rendering is partial (§8) | §2.1, §2.3 |
| `mode` | `replace`, `append`, `clear` implemented (case-insensitive); `update` falls back to a full replacement | §2.1, §2.2 |
| `reset` | Implemented: clears entered values | §2.1 |
| `widgets` | Implemented; a widget used as document root is accepted as a one-widget screen | §2.2 |
| `ping`, `exit` | Implemented (`exit`: `true`/`"session"` closes the session; `"app"` currently closes the session window only) | §2.1, §7 |
| `layout`, `theme`, `state`, `on`, `scripts`, `meta` | Ignored without error; no rendering effect | §2.1, §3, §5 |
| unknown fields | Ignored (forward compatibility) | §2.2 |

Screens appear in order of first appearance; a new screen scrolls to it, an update does not. Entered values are preserved while widget ids stay stable, and cleared by `clear` or `reset` (§2.2). A block without `widgets` creates no screen.

### Icons (§2.3)

The `icon` field of a screen or button accepts a base64 PNG data URI, a base64 SVG data URI or raw SVG, up to 200,000 characters; an undecodable icon is ignored rather than reported as an error. Current limitations: PNG dimensions above 4 megapixels are not rejected, an SVG without `viewBox`/`width`/`height` is accepted, and images are resized to a square instead of preserving aspect ratio (§8).

## 3. Widgets (reference §4)

Each widget is an object with a `type`; unknown widgets are shown as “(unknown element: …)” and never cause an error (§2.2, §4). Implemented types:

- `text` with styles `normal`, `title`, `subtitle`, `muted`, `error`, `success`, `warning`, `code` (§4);
- `divider`, `table` (`columns`, `rows`), `kv` (object or list of pairs) (§4);
- `button` with `label`, `id`, `style`, `send`, `newline`, `confirm`, `icon` (§4). With `send`, the text is written to the session and **no** `click` is emitted; consecutive buttons are grouped on one line;
- `input` (`secret` masks the entry, `numeric` is accepted but not applied at render time), `select` (string or `{label, value}` options), `checkbox`, `progress` (`value` 0–1 or `percent` 0–100) (§4). `secret: true` and `numeric: true` are the synonyms defined in §4; the newer `kind` field is not read yet.

Not implemented: the `image` widget, `table.dense`, `input.kind`, `{{state.key}}` / `{{values.key}}` interpolation (§4), and the common layout fields `span`, `order`, `show`, `hide`, `grow`, `class` (§3.3). Containers are parsed and their children are displayed: `column` stacks its children vertically, while `row`, `grid` and `tabs` lay them out in a horizontal flow (grid tracks and tab selection are not implemented).

## 4. Messages to the requester (reference §7)

Each reply is one object terminated by `\n` on the reply channel; strict JSON applies because no `replyFormat` is declared (§1.3, §7).

```json
{"event":"hello","app":"TuxedoSSH","protocol":1}
```

```json
{"event":"click","screen":"form","button":"submit","values":{"name":"backup","mode":"fast","dry":true}}
```

`hello` is the reply to `{"v":1,"ping":true}` and is used to detect the engine before emitting blocks (§7, §8). `click` carries the target as `button`, the alias permitted by §7 for click events, and `values` holds the current value of every `input`, `select` and `checkbox` with an `id` on that screen (§7). No other event is emitted yet: `change`, `custom`, `mount`/`unmount`, `resize`, `viewport` and `t` are not implemented (§§5.1, 7). The `exit` command is handled as a document field (§2.1) and closes the session or its window.

## 5. Requester-side practices (reference §8)

The general recommendations of §8 apply: detect the engine with `ping`/`hello` instead of assuming it is present, use stable ids and update one card per subject, never put secrets in a block, keep handlers short and deterministic, and keep icons small. When the SSH terminal binding of §1.1 is used, two additional practical points concern the *server-side script* (not the protocol): disabling terminal echo during a dialogue prevents reply lines from being echoed into the stream, and a requester reading that stream MAY ignore lines that are not JSON because the user may also type in the terminal.

## 6. Client-specific behaviour (outside the reference specification)

- The *Interpreted* view is used after a successful connection; *Debug mode* / *Normal mode* switches to the raw stream. Several SSH sessions can remain open at once (§1.1 is per session).
- Diagnostics (invalid block, oversized block) are shown as local terminal text or an `_erreur` card; they are not `error` protocol messages (§5.1).

## 7. Examples and conformance harness (reference §9)

The server examples for this client are maintained in the [TuxedoSSH for Android repository](https://github.com/2nil-web/TuxedoSSH-for-Android/blob/master/server/README.md); they implement the same Level A subset in bash, Python and Node.js. Reference §9 requires a conformance harness for each conformance level an implementation claims: this repository does **not** yet provide one (its `tools/` directory contains only localisation scripts). No formal conformance level is therefore claimed.

## 8. Gaps with respect to TuxedoUI protocol v1

| Missing or partial feature | Reference section | Consequence |
|---|---|---|
| Raw `ESC` inside a payload is appended instead of terminating the block | §1.1, §1.3 | Framing divergence for malformed payloads |
| `spec` not emitted; `hello` has no `spec`, `engine`, `replyFormat`, `languages` or `viewport` | §2.1, §5.4, §7 | Interoperability limited; `languages` is a MUST in §5.4 |
| `mode: "update"` falls back to a full replacement | §2.2 | A patch can silently discard widgets |
| `exit: "app"` closes the session window, not the host application; an `exit` in a chunk does not stop later blocks in that chunk | §2.1, §7 | Command semantics incomplete |
| Icon checks: PNG > 4 MP, SVG `viewBox`, aspect ratio, confirmation-dialog icon | §2.3 | Icons may be misleading or distorted |
| `layout`, breakpoints, spans, ordering, visibility, containers | §3 | No responsive layout (Level B) |
| `theme`, `state`, interpolation, `on`, `scripts`, context API, language hosts | §§2.1, 4, 5 | No scripting (Level C) |
| File mode and `mount`/`unmount` | §1.2 | Not supported (Level D) |
| `image`, `input.kind`, `table.dense`, `change` and other events | §§4, 5.1, 7 | Rendered as unknown or ignored |
| No conformance harness | §9 | No level can be formally claimed |

TuxedoUI protocol v1 is released under the MIT licence; its logo is Copyright © Denis LALANNE (see the reference [`assets/README.md`](https://github.com/2nil-web/TuxedoUIProtocol/blob/master/assets/README.md)). This document is provided under the same licence.
