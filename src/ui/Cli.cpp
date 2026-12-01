#include "ui/Cli.h"
#include "core/Version.h"
#include "i18n/I18n.h"
#if defined(_WIN32)
#  include "ui/WindowLimits.h"
#  include <FL/Fl.H>
#  include <FL/Fl_Button.H>
#  include <FL/Fl_Double_Window.H>
#  include <FL/Fl_Text_Buffer.H>
#  include <FL/Fl_Text_Display.H>
#endif
#include <algorithm>
#include <cctype>
#include <iostream>
#include <string>
#include <vector>

namespace smui {
namespace {

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return s;
}

bool isDigits(const std::string& s) {
    return !s.empty() && std::all_of(s.begin(), s.end(), [](unsigned char c) {
        return std::isdigit(c) != 0;
    });
}

LaunchRequest makeError(std::string message) {
    LaunchRequest r;
    r.kind = LaunchRequest::Kind::Error;
    r.error = true;
    r.message = std::move(message);
    return r;
}

std::string usageText() {
    std::string s;
    s += _("TuxedoSSH - SSH connections\n\n");
    s += _("Usage:\n");
    s += _("  tuxssh                            Show saved profiles\n");
    s += _("  tuxssh <name|id>                   Open a saved profile and connect\n");
    s += _("  tuxssh ssh://user@host[:port]     Direct connection (SSH URL)\n");
    s += _("  tuxssh user@host[:port]           Shorthand form\n");
    s += _("  tuxssh host[:port]                Shorthand form (without user)\n");
    s += _("  tuxssh --list                     List saved profiles\n");
    s += _("  tuxssh --help                     Show this help\n");
    s += _("  tuxssh --version                  Show the semantic version\n");
    s += _("  tuxssh --document <file>          Display a local JSON/JSON5 document\n\n");
    s += _("Options:\n");
    s += _("  --profile <name|id>                 Profile to open (same as positional argument)\n");
    s += _("  --user <user>                      User (override)\n");
    s += _("  --port <port>                      Port (override)\n");
    s += _("  --key <file>                       Import/use a private key\n");
    s += _("  --password <password>              Password or passphrase\n");
    s += _("  --name <label>                     Session label\n");
    s += _("  --json5                           Accept JSON5 in server blocks for this session\n");
    s += _("  --no-json5                        Require strict JSON for this session\n");
    s += _("  --start <command>                  Command sent after connection\n\n");
    s += _("The password can also be provided via TUXSSH_SECRET (recommended):\n");
    s += _("  TUXSSH_SECRET=password tuxssh server\n");
    s += _("Warning: --password is visible in the process list.\n");
    return s;
}

std::string listText(const std::vector<sm::Profile>& profiles) {
    if (profiles.empty()) return _("No saved profiles.");
    std::string s = _("Saved profiles:\n");
    for (const auto& p : profiles) {
        s += "  - " + p.displayName() + "  [" + p.id + "]  " + p.address() + "\n";
    }
    return s;
}

bool matchProfile(const sm::Profile& p, const std::string& query) {
    if (p.id == query) return true;
    const std::string q = lower(query);
    if (!p.name.empty() && lower(p.name) == q) return true;
    return !p.displayName().empty() && lower(p.displayName()) == q;
}

bool parsePort(const std::string& text, int& port) {
    if (!isDigits(text)) return false;
    long value = 0;
    for (char c : text) {
        value = value * 10 + (c - '0');
        if (value > 65535) return false;
    }
    if (value < 1) return false;
    port = static_cast<int>(value);
    return true;
}

bool parseTarget(const std::string& input, sm::Profile& p, std::string& error) {
    std::string s = input;
    if (s.rfind("ssh://", 0) == 0) {
        s.erase(0, 6);
    } else if (s.find("://") != std::string::npos) {
        error = std::string(_("Only the ssh:// scheme is supported: ")) + input;
        return false;
    }

    std::string user;
    std::string hostPort = s;
    const std::size_t at = s.rfind('@');
    if (at != std::string::npos) {
        user = s.substr(0, at);
        hostPort = s.substr(at + 1);
    }

    std::string host;
    std::string portText;
    if (!hostPort.empty() && hostPort.front() == '[') {
        const std::size_t close = hostPort.find(']');
        if (close == std::string::npos) {
            error = std::string(_("Missing closing bracket in IPv6 address: ")) + input;
            return false;
        }
        host = hostPort.substr(1, close - 1);
        if (close + 1 < hostPort.size()) {
            if (hostPort[close + 1] != ':') {
                error = std::string(_("Invalid address: ")) + input;
                return false;
            }
            portText = hostPort.substr(close + 2);
        }
    } else {
        const std::size_t colon = hostPort.rfind(':');
        if (colon != std::string::npos && isDigits(hostPort.substr(colon + 1))) {
            host = hostPort.substr(0, colon);
            portText = hostPort.substr(colon + 1);
        } else {
            host = hostPort;
        }
    }

    if (host.empty()) {
        error = std::string(_("Missing host: ")) + input;
        return false;
    }
    int port = 22;
    if (!portText.empty() && !parsePort(portText, port)) {
        error = std::string(_("Invalid port: ")) + portText;
        return false;
    }

    p.host = host;
    p.user = user;
    p.port = port;
    p.useKey = false;
    p.keyFile.clear();
    p.keyLabel.clear();
    p.startCommand.clear();
    p.icon.clear();
    p.iconColor = -1;
    // On ne fabrique pas de nom : seul --name doit être considéré comme le
    // "nom de la connexion". Sans nom, le titre de la fenêtre utilisera le host
    // et la commande de démarrage.
    return true;
}

bool nextValue(const std::vector<std::string>& args, std::size_t& i,
               const std::string& option, std::string& value, std::string& error) {
    if (i + 1 >= args.size()) {
        error = std::string(_("Missing value for ")) + option;
        return false;
    }
    value = args[++i];
    return true;
}

} // namespace

LaunchRequest parseCommandLine(int argc, char** argv, const std::vector<sm::Profile>& profiles) {
    std::vector<std::string> args;
    for (int i = 1; i < argc; ++i) args.emplace_back(argv[i] ? argv[i] : "");

    LaunchRequest request;
    std::string target;
    bool targetSet = false;
    bool explicitProfile = false;
    bool endOfOptions = false;

    std::string userOverride, portOverride, keyPath, secret, nameOverride, startOverride;
    bool userSet = false, portSet = false, secretSet = false, nameSet = false, startSet = false;
    bool json5Set = false, json5Value = false;

    for (std::size_t i = 0; i < args.size(); ++i) {
        const std::string& arg = args[i];
        if (!endOfOptions && arg == "--") { endOfOptions = true; continue; }
        if (endOfOptions || arg.empty() || arg.front() != '-') {
            if (!targetSet) { target = arg; targetSet = true; }
            else return makeError(std::string(_("Too many arguments: ")) + arg);
            continue;
        }

        if (arg == "--help" || arg == "-h") {
            request.kind = LaunchRequest::Kind::Help;
            request.message = usageText();
            return request;
        }
        if (arg == "--version" || arg == "-V") {
            if (!sm::isValidSemVer(sm::kVersion)) {
                return makeError(std::string("Invalid semantic version: ") + sm::kVersion);
            }
            request.kind = LaunchRequest::Kind::Version;
            request.message = std::string("TuxedoSSH ") + sm::kVersion;
            return request;
        }
        if (arg == "--list" || arg == "-l") {
            request.kind = LaunchRequest::Kind::List;
            request.message = listText(profiles);
            return request;
        }
        if (arg == "--document" || arg == "-d") {
            std::string value;
            std::string error;
            if (!nextValue(args, i, arg, value, error)) return makeError(error);
            if (targetSet) return makeError(_("Too many arguments"));
            request.kind = LaunchRequest::Kind::Document;
            request.documentPath = value;
            return request;
        }

        std::string value;
        std::string error;
        if (arg == "--profile" || arg == "-P") {
            if (!nextValue(args, i, arg, value, error)) return makeError(error);
            if (targetSet) return makeError(_("Profile specified twice"));
            target = value;
            targetSet = true;
            explicitProfile = true;
        } else if (arg == "--user") {
            if (!nextValue(args, i, arg, value, error)) return makeError(error);
            userOverride = value;
            userSet = true;
        } else if (arg == "--port") {
            if (!nextValue(args, i, arg, value, error)) return makeError(error);
            portOverride = value;
            portSet = true;
        } else if (arg == "--key") {
            if (!nextValue(args, i, arg, value, error)) return makeError(error);
            keyPath = value;
            request.keyProvided = true;
        } else if (arg == "--password" || arg == "-p" || arg == "--secret") {
            if (!nextValue(args, i, arg, value, error)) return makeError(error);
            secret = value;
            secretSet = true;
        } else if (arg == "--name") {
            if (!nextValue(args, i, arg, value, error)) return makeError(error);
            nameOverride = value;
            nameSet = true;
        } else if (arg == "--json5" || arg == "--no-json5") {
            json5Set = true;
            json5Value = (arg == "--json5");
        } else if (arg == "--start") {
            if (!nextValue(args, i, arg, value, error)) return makeError(error);
            startOverride = value;
            startSet = true;
        } else {
            return makeError(std::string(_("Unknown option: ")) + arg);
        }
    }

    if (!targetSet) {
        request.kind = LaunchRequest::Kind::None;
        return request;
    }

    const sm::Profile* matched = nullptr;
    for (const auto& p : profiles) {
        if (matchProfile(p, target)) { matched = &p; break; }
    }
    if (explicitProfile && !matched) {
        return makeError(std::string(_("Profile not found: ")) + target);
    }

    if (matched) {
        request.kind = LaunchRequest::Kind::Profile;
        request.profileId = matched->id;
        request.profile = *matched;
    } else {
        std::string error;
        if (!parseTarget(target, request.profile, error)) return makeError(error);
        request.kind = LaunchRequest::Kind::Inline;
    }

    if (userSet) request.profile.user = userOverride;
    if (portSet) {
        int port = 0;
        if (!parsePort(portOverride, port)) return makeError(std::string(_("Invalid port: ")) + portOverride);
        request.profile.port = port;
    }
    if (nameSet) request.profile.name = nameOverride;
    if (startSet) request.profile.startCommand = startOverride;
    if (json5Set) {
        request.json5Provided = true;
        request.json5 = json5Value;
        request.profile.json5 = json5Value;
    }

    request.keyPath = keyPath;
    request.secret = secret;
    request.secretProvided = secretSet;
    return request;
}

void showCliMessage(const LaunchRequest& request) {
#if defined(_WIN32)
    // L'application est une interface graphique : pas de console attachée.
    // Une fenêtre texte scrollable affiche l'intégralité du message (l'aide
    // peut être longue) au lieu du petit dialogue fl_message.
    const char* title = _("TuxedoSSH");
    switch (request.kind) {
    case LaunchRequest::Kind::Help:  title = _("TuxedoSSH - Help"); break;
    case LaunchRequest::Kind::List:  title = _("TuxedoSSH - Profiles"); break;
    case LaunchRequest::Kind::Error: title = _("TuxedoSSH - Error"); break;
    default: break;
    }

    // Déclaré avant la fenêtre : le buffer doit survivre au widget qui l'utilise.
    Fl_Text_Buffer buffer;
    buffer.text(request.message.c_str());

    Fl_Double_Window win(820, 600, title);
    win.size_range(kMinWindowWidth, kMinWindowHeight);
    Fl_Text_Display text(10, 10, 800, 540);
    text.buffer(buffer);
    text.textfont(FL_COURIER);
    text.textsize(14);
    text.wrap_mode(Fl_Text_Display::WRAP_AT_BOUNDS, 0);

    Fl_Button ok(710, 560, 100, 30, _("OK"));
    ok.callback([](Fl_Widget*, void* w) { static_cast<Fl_Window*>(w)->hide(); }, &win);

    int sx = 0, sy = 0, sw = 820, sh = 600;
    Fl::screen_xywh(sx, sy, sw, sh);
    win.position(sx + (sw - win.w()) / 2, sy + (sh - win.h()) / 2);

    win.callback([](Fl_Widget*, void* w) { static_cast<Fl_Window*>(w)->hide(); }, &win);
    win.end();
    win.resizable(text);
    win.set_modal();
    win.show();
    while (win.shown()) Fl::wait();
#else
    std::cout << request.message << std::endl;
#endif
}

} // namespace smui
