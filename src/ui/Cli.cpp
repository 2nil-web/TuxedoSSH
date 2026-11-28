#include "ui/Cli.h"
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
    return
        "SshMask - connexions SSH\n\n"
        "Usage :\n"
        "  sshmask                            Afficher la liste des profils\n"
        "  sshmask <nom|id>                   Ouvrir un profil enregistré et se connecter\n"
        "  sshmask ssh://user@host[:port]     Connexion directe (URL SSH)\n"
        "  sshmask user@host[:port]           Forme abrégée\n"
        "  sshmask host[:port]                Forme abrégée (sans utilisateur)\n"
        "  sshmask --list                     Lister les profils enregistrés\n"
        "  sshmask --help                     Afficher cette aide\n\n"
        "Options :\n"
        "  --profile <nom|id>                 Profil à ouvrir (équivalent du paramètre positionnel)\n"
        "  --user <user>                      Utilisateur (surcharge)\n"
        "  --port <port>                      Port (surcharge)\n"
        "  --key <fichier>                    Importer/utiliser une clé privée\n"
        "  --password <mdp>                   Mot de passe ou phrase secrète\n"
        "  --name <libellé>                   Libellé de la session\n"
        "  --start <commande>                 Commande envoyée après connexion\n\n"
        "Le mot de passe peut aussi être fourni via SSHMASK_SECRET (recommandé) :\n"
        "  SSHMASK_SECRET=mdp sshmask serveur\n"
        "Attention : --password est visible dans la liste des processus.\n";
}

std::string listText(const std::vector<sm::Profile>& profiles) {
    if (profiles.empty()) return "Aucun profil enregistré.";
    std::string s = "Profils enregistrés :\n";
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
        error = "Seul le schéma ssh:// est pris en charge : " + input;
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
            error = "Crochet fermant manquant dans l'adresse IPv6 : " + input;
            return false;
        }
        host = hostPort.substr(1, close - 1);
        if (close + 1 < hostPort.size()) {
            if (hostPort[close + 1] != ':') {
                error = "Adresse invalide : " + input;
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
        error = "Hôte manquant : " + input;
        return false;
    }
    int port = 22;
    if (!portText.empty() && !parsePort(portText, port)) {
        error = "Port invalide : " + portText;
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
        error = "Valeur manquante pour " + option;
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

    for (std::size_t i = 0; i < args.size(); ++i) {
        const std::string& arg = args[i];
        if (!endOfOptions && arg == "--") { endOfOptions = true; continue; }
        if (endOfOptions || arg.empty() || arg.front() != '-') {
            if (!targetSet) { target = arg; targetSet = true; }
            else return makeError("Trop d'arguments : " + arg);
            continue;
        }

        if (arg == "--help" || arg == "-h") {
            request.kind = LaunchRequest::Kind::Help;
            request.message = usageText();
            return request;
        }
        if (arg == "--list" || arg == "-l") {
            request.kind = LaunchRequest::Kind::List;
            request.message = listText(profiles);
            return request;
        }

        std::string value;
        std::string error;
        if (arg == "--profile" || arg == "-P") {
            if (!nextValue(args, i, arg, value, error)) return makeError(error);
            if (targetSet) return makeError("Profil spécifié deux fois");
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
        } else if (arg == "--start") {
            if (!nextValue(args, i, arg, value, error)) return makeError(error);
            startOverride = value;
            startSet = true;
        } else {
            return makeError("Option inconnue : " + arg);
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
        return makeError("Profil introuvable : " + target);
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
        if (!parsePort(portOverride, port)) return makeError("Port invalide : " + portOverride);
        request.profile.port = port;
    }
    if (nameSet) request.profile.name = nameOverride;
    if (startSet) request.profile.startCommand = startOverride;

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
    const char* title = "SshMask";
    switch (request.kind) {
    case LaunchRequest::Kind::Help:  title = "SshMask - Aide"; break;
    case LaunchRequest::Kind::List:  title = "SshMask - Profils"; break;
    case LaunchRequest::Kind::Error: title = "SshMask - Erreur"; break;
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

    Fl_Button ok(710, 560, 100, 30, "OK");
    ok.callback([](Fl_Widget*, void* w) { static_cast<Fl_Window*>(w)->hide(); }, &win);

    int sx = 0, sy = 0, sw = 820, sh = 600;
    Fl::screen_xywh(sx, sy, sw, sh);
    win.position(sx + (sw - win.w()) / 2, sy + (sh - win.h()) / 2);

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
