# TuxedoSSH for PC

**Give your SSH session a smart and fancy look !**

*If you want the Android Smartphone version, [go there](https://github.com/2nil-web/TuxedoSSH-for-Android).*

![TuxedoSSH](SmartTuxSSH.png "TuxedoSSH")

TuxedoSSH is a small SSH GUI built with **C++17**, **FLTK 1.4**, **libssh2**,
**GNU Make** (*and Visual Studio x64 on Windows*).

Current version: **1.0.0**. TuxedoSSH for PC follows
[Semantic Versioning 2.0.0](https://semver.org/): the public API is the JSON
protocol, the command line and the behavior documented in this README.

## Protocol

TuxedoSSH for PC implements a subset of **[TuxedoUI protocol version 1](https://github.com/2nil-web/TuxedoUIProtocol/blob/master/PROTOCOL.md)** (`"spec": "tuxedo-ui/1"`, `"v": 1`; local copy: `../00-TuxedoUIProtocol/PROTOCOL.md`). The normative specification is maintained in the [TuxedoUIProtocol repository](https://github.com/2nil-web/TuxedoUIProtocol) in English, French and Spanish; it is **programming language agnostic** and **transport agnostic**.

This repository's [PROTOCOL.md](PROTOCOL.md) is a **non-normative implementation profile**: it describes the supported subset of TuxedoUI protocol v1 and names, point by point, the sections of the reference it is based on ([French profile](PROTOCOL.fr.md)). The engine implements the optional terminal-stream framing of §1.1 over SSH; strict JSON is the base format and JSON5 input is opt-in (§1.3). Replies use strict JSON lines; no `replyFormat` is announced, which the reference defines as the default (§§1.3, 7). The implemented core partially covers Level A and does not claim Levels B–D; see `PROTOCOL.md` §8 for the gaps.

TuxedoUI protocol v1 is released under the MIT licence; its logo is Copyright © Denis LALANNE (see the reference [`assets/README.md`](https://github.com/2nil-web/TuxedoUIProtocol/blob/master/assets/README.md)).

## Dependencies (Debian/Ubuntu)

```bash
sudo apt install build-essential libfltk1.4-dev libssh2-1-dev libssl-dev
```

## Build

```bash
make
```

The binary is named `tuxssh` on Linux and `tuxssh.exe` on Windows.
Press `Esc` at any time to quit the application, including from a modal window.

The `SmartTuxSSH.png` icon is embedded into the executable on every platform:
`windres` generates a PE resource on Windows, while `ld -r -b binary` generates
an ELF object on Linux. No external image file is needed at runtime.

## Run

```bash
./tuxssh
```

Without arguments, the profile window is shown. A connection can also be
started directly from the command line, both with GNU Make and with the Visual
Studio build:

```bash
./tuxssh "Prod"                         # saved profile (name or id)
./tuxssh ssh://alice@srv.example:2222   # inline SSH URL
./tuxssh alice@srv.example              # shorthand (port 22)
./tuxssh srv.example --user alice --port 2222 --key ~/.ssh/id_ed25519
```

Useful options:

- `--profile <name|id>` — explicit saved profile (equivalent to the positional argument).
- `--user <user>`, `--port <port>` — override the target.
- `--key <file>` — import the private key into the local keystore and use it.
- `--password <pwd>` — password / key passphrase. Prefer `TUXSSH_SECRET=<pwd>`
  to avoid exposing it in the process list.
- `--name <label>`, `--start <command>` — session label and command sent after connection.
- `--json5` / `--no-json5` — accept or require strict JSON for this launch only.
  Saved settings and profiles are not modified.
- `--list` — list saved profiles; `--help` — full help; `--version` — show the semantic version.

The connection window title is the connection name when one is set (with
`--name` or in a saved profile). Otherwise it is the host, followed by the
start command when there is one.

If a secret is needed and neither `--password` nor `TUXSSH_SECRET` is provided,
the usual password/passphrase prompt is displayed. On Windows, `--help`,
`--list` and errors are shown in a resizable, scrollable FLTK text window with
the complete message (the GUI build has no console). `--list` and `--help`
print to stdout on Linux.

## Localization

TuxedoSSH uses GNU gettext catalogs (`po/*.po` → `po/*.mo`) with an embedded
MO loader, so the Windows MSVC build needs no libintl DLL. English, French,
Spanish, German, Italian, Portuguese, Arabic and Chinese are included.

The language is selected from `TUXSSH_LANG`, `LANGUAGE`, `LC_ALL`,
`LC_MESSAGES` and `LANG` (in that order):

```bash
LANG=fr_FR.UTF-8 ./tuxssh
LANG=es_ES.UTF-8 ./tuxssh
```

To regenerate the template, the catalogs and the embedded byte arrays after
editing source strings or translations:

```powershell
powershell -ExecutionPolicy Bypass -File tools/extract-messages.ps1
powershell -ExecutionPolicy Bypass -File tools/build-catalogs.ps1
```

## Build with Visual Studio (Windows 11)

Open `TuxedoSSH.sln`, select `x64 / Release` (or `Debug`) and press `F7`.
The executable is written to `x64\Release\tuxssh.exe`. The Windows icon and
the PNG used by FLTK are embedded as resources, so no `SmartTuxSSH.png` is
needed next to it. libssh2 and libcrypto are linked **statically**: no libssh2,
OpenSSL or zlib DLL is needed at runtime.

FLTK 1.4.5 (MSVC x64) is expected in `C:\fltk\1.4.5`. The static MSVC builds of
libssh2 and OpenSSL are vendored in `msvc\lib`; see [msvc/README.md](msvc/README.md)
for details and how to override those paths or rebuild them.

## Features

- SSH connection profiles (host, port, user, password or private key)
- A successful connection switches to the Normal view: only the Interpreted
  panel fills the window. The status label, the Refresh/Reconnect/Close buttons,
  the input field and the Send button are hidden. If the connection fails, the
  window falls back to the debug view so the raw stream can be inspected.
- In the debug view, `Refresh` (or `F5` in any connection window) restarts the
  current SSH connection. The `Reconnect` button only does so once the session
  has been disconnected.
- In any connection window, press `F12` or right-click and choose
  `Debug mode` / `Normal mode` to switch between the single Interpreted view
  and the raw debug view. There are no tabs and no separate debug launch.
- Activating another connection keeps existing connection windows open: several
  SSH sessions can run at the same time.
- Single Interpreted view for TuxedoUI protocol v1 documents (Level A subset, see [PROTOCOL.md](PROTOCOL.md))
- Raw view copy: select text with the mouse then `Copy selection` / `Ctrl+C`,
  or use `Copy all` / `Ctrl+Shift+C` to copy the whole raw buffer
- Renders protocol widgets: text, divider, table, kv, button, input, select, checkbox, progress
- Strict JSON is the base data format and the default (reference §1.3); JSON5
  blocks are opt-in. Enable them globally in `Settings` or per connection
  (`Use general setting` / `Enable JSON5` / `Strict JSON`). The command line can
  override the choice for one launch only. Replies are strict JSON on one line;
  no `replyFormat` is announced, which the reference defines as the default.
  HJSON is not implemented. The accepted grammar is JSON5 (ECMAScript 5.1):
  comments, trailing commas, unquoted identifiers, single quotes, hexadecimal
  numbers, `\uXXXX` escapes and JSON5 whitespace/line terminators. ES6-only
  `\u{...}` escapes are not accepted. See [PROTOCOL.md](PROTOCOL.md) §§1–4.
- Button actions: `send` (raw shell input) and `click` events with collected form values
- Server `exit` command handling (`session` / `app`)
- Known-host fingerprint persistence
- Main window and per-connection window positions and sizes are remembered in `settings.json`
- English, French, Spanish, German, Italian, Portuguese, Arabic and Chinese
  interface. Choose `System` or one of those languages in `Settings`; the choice
  is stored in `settings.json` and applied immediately. `System` follows
  `TUXSSH_LANG` / GNU locale variables, then the Windows UI locale when none of
  those are set.
- Profile/settings storage in `$HOME/.config/tuxssh/` (Linux) or
  `%USERPROFILE%\.config\tuxssh\` (Windows)

## Notes

- This is a focused PC port implementing a partial Level A subset of TuxedoUI protocol v1 and the core workflow; see [PROTOCOL.md](PROTOCOL.md) §8 for the current gaps.
- FLTK 1.4 is required (`Fl_Terminal`, `Fl_PNG_Image`).
- The title bar icon is embedded at build time from `SmartTuxSSH.png`; no external file is needed.
- Keys are stored locally in the `keys/` subdirectory of the config directory;
  protect that directory appropriately. The app always uses `tuxssh` as the
  directory name and does not read the former `tuxssh-pc` directory.
- Compiles and runs under Linux and Windows.
