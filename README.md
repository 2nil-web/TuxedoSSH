# SshMask for PC

*If you want to the Android version [go there](https://github.com/2nil-web/SshMask).*

![](SshMask.svg "SSHMask")

PC version of SshMask, built with **C++17**, **FLTK 1.4**, **libssh2**, **GNU Make** (*and Visual Studio only under Windows*).

## Dependencies (Debian/Ubuntu)

```bash
sudo apt install build-essential libfltk1.4-dev libssh2-1-dev libssl-dev
```

## Build

```bash
cd pc
make
```

The binary is named `sshmask` on Linux and `sshmask.exe` on Windows.
Press `Esc` at any time to quit the application, including from a modal window.
The SVG icon is embedded into the executable on every platform: `windres`
generates a PE resource on Windows, while `ld -r -b binary` generates an ELF
object from `SshMask.svg` on Linux. No external SVG file is needed at runtime.

## Run

```bash
./sshmask
```

Without arguments, the profile window is shown. A connection can also be
started directly from the command line, both with GNU Make and with the Visual
Studio build:

```bash
./sshmask "Prod"                         # saved profile (name or id)
./sshmask ssh://alice@srv.example:2222   # inline SSH URL
./sshmask alice@srv.example              # shorthand (port 22)
./sshmask srv.example --user alice --port 2222 --key ~/.ssh/id_ed25519
```

Useful options:

- `--profile <name|id>` — explicit saved profile (equivalent to the positional argument).
- `--user <user>`, `--port <port>` — override the target.
- `--key <file>` — import the private key into the local keystore and use it.
- `--password <pwd>` — password / key passphrase. Prefer `SSHMASK_SECRET=<pwd>`
  to avoid exposing it in the process list.
- `--name <label>`, `--start <command>` — session label and command sent after connection.
- `--list` — list saved profiles; `--help` — full help.

The connection window title is the connection name when one is set (with
`--name` or in a saved profile). Otherwise it is the host, followed by the
start command when there is one.

If a secret is needed and neither `--password` nor `SSHMASK_SECRET` is provided,
the usual password/passphrase prompt is displayed. On Windows, `--help`,
`--list` and errors are shown in a resizable, scrollable FLTK text window with
the complete message (the GUI build has no console). `--list` and `--help`
print to stdout on Linux.

## Build with Visual Studio (Windows 11)

Open `SshMaskFltk.sln`, select `x64 / Release` (or `Debug`) and press `F7`.
The executable is written to `x64\Release\sshmask.exe`. The Windows icon and
the SVG used by FLTK are embedded as resources, so no `SshMask.svg` is needed
next to it. libssh2 and libcrypto are linked **statically**: no libssh2,
OpenSSL or zlib DLL is needed at runtime.

FLTK 1.4.5 (MSVC x64) is expected in `C:\fltk\1.4.5`. The static MSVC builds of
libssh2 and OpenSSL are vendored in `msvc\lib`; see [msvc/README.md](msvc/README.md)
for details and how to override those paths or rebuild them.

## Features

- SSH connection profiles (host, port, user, password or private key)
- A successful connection switches to the Normal view: only the Interpreted
  panel fills the window. The status label, the Reconnecter/Fermer buttons, the
  input field and the Envoyer button are hidden. If the connection fails, the
  window falls back to the tabbed debug view so the raw stream can be inspected.
  The `Debugger connexion` button in the profile window starts a connection
  directly in this tabbed debug view.
- In any connection window, press `F12` or right-click and choose
  `Mode debug` / `Mode normal` to switch between the tabbed debug view and the
  single Interpreted view.
- Activating another connection keeps existing connection windows open: several
  SSH sessions can run at the same time.
- Interpreted/Raw tabs for the SshMask JSON protocol (`PROTOCOL.md`)
- Raw tab copy: select text with the mouse then `Copier la sélection` / `Ctrl+C`,
  or use `Tout copier` / `Ctrl+Maj+C` to copy the whole tab
- Renders protocol widgets: text, divider, table, kv, button, input, select, checkbox, progress
- Button actions: `send` (raw shell input) and `click` events with collected form values
- Server `exit` command handling (`session` / `app`)
- Known-host fingerprint persistence
- Main window and per-connection window positions and sizes are remembered in `settings.json`
- Profile/settings storage in `$HOME/.config/sshmask/` (Linux) or
  `%USERPROFILE%\.config\sshmask\` (Windows)

## Notes

- This is an initial PC port focused on protocol compatibility and core workflow.
- FLTK 1.4 is required (`Fl_Terminal`, `Fl_SVG_Image`).
- The title bar icon is embedded at build time from `SshMask.svg`; no external file is needed.
- Keys are stored locally in the `keys/` subdirectory of the config directory;
  protect that directory appropriately. The app always uses `sshmask` as the
  directory name and does not read the former `sshmask-pc` directory.
- Compiles and run under Linux and Windows.
