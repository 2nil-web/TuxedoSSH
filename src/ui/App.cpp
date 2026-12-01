#include "ui/App.h"
#include "i18n/I18n.h"
#include "ui/Cli.h"
#include "ui/ProfilesWindow.h"
#include "ui/SessionWindow.h"
#include "ui/ProfileEditDialog.h"
#include "core/Naming.h"
#include "core/KeyFormat.h"
#include <FL/Fl.H>
#include <FL/fl_ask.H>
#include <FL/Fl_Secret_Input.H>
#include <FL/Fl_Window.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Box.H>
#include <algorithm>
#include <cstdlib>
#include <exception>
#include <random>

namespace smui {

namespace {
// Tolérance pour les bords invisibles des fenêtres Windows (redimensionnement
// maximisé ou ancré en haut de l'écran).
constexpr int kScreenEdgeTolerance = 40;

// Vrai si la fenêtre occupe tout l'écran, ou au moins toute sa hauteur
// (maximisation verticale / ancrage en haut). Dans ces deux cas, sa géométrie
// ne doit pas être mémorisée : elle dépend de l'écran courant, pas d'une
// préférence utilisateur.
bool fillsScreenHeight(const Fl_Window* w) {
    if (!w || w->w() <= 0 || w->h() <= 0) return false;
    int sx = 0, sy = 0, sw = 0, sh = 0;
    Fl::screen_work_area(sx, sy, sw, sh, w->x() + w->w() / 2, w->y() + w->h() / 2);
    if (sw <= 0 || sh <= 0) return false;
    const int left = w->x();
    const int top = w->y();
    const int right = left + w->w();
    const int bottom = top + w->h();
    const bool full = left <= sx + kScreenEdgeTolerance &&
                      top <= sy + kScreenEdgeTolerance &&
                      right >= sx + sw - kScreenEdgeTolerance &&
                      bottom >= sy + sh - kScreenEdgeTolerance;
    const bool vertical = top <= sy + kScreenEdgeTolerance &&
                          bottom >= sy + sh - kScreenEdgeTolerance;
    return full || vertical;
}

// La suppression d'une fenêtre fermée est différée : elle peut être détruite
// alors que FLTK distribue encore un événement à cette fenêtre.
struct SessionCloseCtx {
    App* app;
    SessionWindow* session;
    std::shared_ptr<bool> alive;
};
} // namespace

App::App() : store_(), settings_(store_.loadSettings()), profiles_(store_.loadProfiles()) {}

App::~App() {
    *alive_ = false; // rend inertes les awake() de fermeture déjà postés
    saveWindowPositions();
    sessionWindows_.clear();
    profilesWin_.reset();
}

void App::run(int argc, char** argv) {
    const LaunchRequest request = parseCommandLine(argc, argv, profiles_);
    switch (request.kind) {
    case LaunchRequest::Kind::Version:
    case LaunchRequest::Kind::Help:
    case LaunchRequest::Kind::List:
    case LaunchRequest::Kind::Error:
        showCliMessage(request);
        return;
    case LaunchRequest::Kind::None:
        showProfiles();
        return;
    case LaunchRequest::Kind::Document:
        openDocument(request.documentPath);
        return;
    case LaunchRequest::Kind::Profile:
    case LaunchRequest::Kind::Inline:
        if (launch(request)) return;
        showProfiles(); // lancement annulé ou impossible : on revient à la liste
        return;
    }
}

void App::saveProfiles() { store_.saveProfiles(profiles_); }
void App::reloadProfiles() { profiles_ = store_.loadProfiles(); if (profilesWin_) profilesWin_->refresh(); }

void App::updateSettings(const sm::Settings& s) {
    const bool languageChanged = s.language != settings_.language;
    settings_ = s;
    store_.saveSettings(settings_);
    for (auto& session : sessionWindows_) if (session) session->applySettings();
    if (languageChanged) {
        tuxssh::i18n::setLanguage(settings_.language.c_str());
        retranslate();
    }
}

void App::retranslate() {
    if (profilesWin_) profilesWin_->retranslate();
    for (auto& session : sessionWindows_) if (session) session->retranslate();
}

void App::saveWindowPositions() {
    if (profilesWin_ && profilesWin_->window()) {
        Fl_Window* w = profilesWin_->window();
        if (fillsScreenHeight(w)) {
            // Maximisée (en totalité ou en hauteur) : ne pas toucher à la
            // géométrie précédemment mémorisée.
        } else {
            settings_.mainWindow = {w->x(), w->y(), w->w(), w->h(), true};
        }
    }
    for (auto& session : sessionWindows_) {
        if (!session || !session->window()) continue;
        Fl_Window* w = session->window();
        settings_.sessionWindows[session->positionKey()] = {w->x(), w->y(), w->w(), w->h(), true};
    }
    store_.saveSettings(settings_);
}

void App::openProfileEditor(const std::string& id) {
    ProfileEditDialog dlg(*this, id);
    if (dlg.show() && profilesWin_) profilesWin_->refresh();
}

void App::deleteProfile(const std::string& id) {
    std::string keyFile;
    for (auto& p : profiles_) if (p.id == id) keyFile = p.keyFile;
    profiles_.erase(std::remove_if(profiles_.begin(), profiles_.end(), [&](auto& p){return p.id==id;}), profiles_.end());
    saveProfiles();
    if (!keyFile.empty()) store_.deleteKey(keyFile);
}

void App::duplicateProfile(const std::string& id) {
    sm::Profile src;
    bool found=false;
    for (auto& p : profiles_) if (p.id==id) { src=p; found=true; break; }
    if (!found) return;
    std::vector<std::string> names;
    for (auto& p : profiles_) names.push_back(p.displayName());
    sm::Profile np = src;
    // gen id
    static std::mt19937_64 rng{std::random_device{}()};
    static const char* hex="0123456789abcdef"; np.id.assign(32,'0'); for(int i=0;i<32;i++) np.id[i]=hex[rng()%16];
    np.name = sm::Naming::copyName(src.displayName(), names, _("copy"));
    if (!src.keyFile.empty()) {
        np.keyFile = store_.duplicateKey(src.keyFile);
        if (np.keyFile.empty()) np.keyLabel.clear();
    }
    // insert after src
    auto it = std::find_if(profiles_.begin(), profiles_.end(), [&](auto& p){return p.id==id;});
    profiles_.insert(it==profiles_.end()?profiles_.end():it+1, np);
    saveProfiles();
}

static std::string askSecret(const std::string& title, const std::string& label, bool& ok) {
    ok = false;
    Fl_Window win(420, 140, title.c_str());
    Fl_Box lbl(10,10,400,25,label.c_str()); lbl.align(FL_ALIGN_LEFT|FL_ALIGN_INSIDE);
    Fl_Secret_Input in(10,40,400,30);
    Fl_Button cancel(210,85,95,30,_("Cancel"));
    Fl_Button go(315,85,95,30,_("Connect"));
    std::string result;
    cancel.callback([](Fl_Widget*,void*w){((Fl_Window*)w)->hide();},&win);
    struct C{Fl_Window* w; Fl_Secret_Input* i; std::string* r; bool* ok;};
    C c{&win,&in,&result,&ok};
    go.callback([](Fl_Widget*,void*u){auto*c=(C*)u;*c->r=c->i->value();*c->ok=true;c->w->hide();},&c);
    win.callback([](Fl_Widget*, void* w){ static_cast<Fl_Window*>(w)->hide(); }, &win);
    win.end(); win.set_modal(); win.show();
    while (win.shown()) Fl::wait();
    return result;
}

bool App::acquireSecret(const sm::Profile& p, const std::string& supplied,
                        bool suppliedProvided, std::string& out) {
    out.clear();
    if (suppliedProvided) {
        out = supplied;
        return true;
    }
    // Permet d'éviter de faire apparaître le secret dans la liste des processus.
    if (const char* env = std::getenv("TUXSSH_SECRET")) {
        if (*env) {
            out = env;
            return true;
        }
    }

    bool needs = !p.useKey;
    if (p.useKey) {
        try { needs = sm::KeyFormat::isEncrypted(store_.readKey(p.keyFile)); }
        catch (...) { needs = true; }
    }
    if (!needs) return true;

    bool ok = false;
    out = askSecret(p.displayName(), p.useKey ? _("Passphrase for the key:") : _("Password:"), ok);
    return ok;
}

void App::connectProfile(const std::string& id, bool debug) {
    sm::Profile p;
    bool found=false; for(auto&x:profiles_) if(x.id==id){p=x;found=true;break;}
    if(!found) return;
    std::string secret;
    if (!acquireSecret(p, std::string(), false, secret)) return;
    // Une nouvelle connexion coexiste avec les sessions déjà ouvertes.
    auto session = std::make_unique<SessionWindow>(*this, p, debug);
    auto* window = session.get();
    sessionWindows_.push_back(std::move(session));
    window->show();
    window->start(secret);
}

void App::openDocument(const std::string& path) {
    sm::Profile p;
    p.host = "document";
    p.name = path;
    p.useKey = false;
    auto session = std::make_unique<SessionWindow>(*this, p, true);
    auto* window = session.get();
    sessionWindows_.push_back(std::move(session));
    window->show();
    window->loadDocumentFile(path);
}

bool App::launch(const LaunchRequest& request) {
    sm::Profile p = request.profile;
    // La ligne de commande ne modifie pas les réglages persistés : elle ne vaut que pour cette session.
    if (request.json5Provided) p.json5 = request.json5;
    if (request.keyProvided) {
        try {
            const auto key = store_.importKeyFile(request.keyPath);
            p.useKey = true;
            p.keyFile = key.first;
            p.keyLabel = key.second;
        } catch (const std::exception& e) {
            LaunchRequest err;
            err.kind = LaunchRequest::Kind::Error;
            err.error = true;
            err.message = std::string(_("Cannot import key '")) + request.keyPath +
                          "': " + e.what();
            showCliMessage(err);
            return false;
        }
    }

    std::string secret;
    if (!acquireSecret(p, request.secret, request.secretProvided, secret)) return false;

    auto session = std::make_unique<SessionWindow>(*this, p);
    auto* window = session.get();
    sessionWindows_.push_back(std::move(session));
    window->show();
    window->start(secret);
    return true;
}

void App::showProfiles() {
    if (!profilesWin_) profilesWin_ = std::make_unique<ProfilesWindow>(*this);
    profilesWin_->show();
}
void App::onSessionClosed(SessionWindow* session) {
    auto* ctx = new SessionCloseCtx{this, session, alive_};
    Fl::awake([](void* v) {
        auto* c = static_cast<SessionCloseCtx*>(v);
        if (*c->alive) c->app->removeSession(c->session);
        delete c;
    }, ctx);
}

void App::removeSession(SessionWindow* session) {
    auto it = std::find_if(sessionWindows_.begin(), sessionWindows_.end(),
                           [session](auto& s){ return s.get() == session; });
    if (it != sessionWindows_.end()) sessionWindows_.erase(it);
}

std::string App::uniqueSessionKey(const std::string& base) const {
    auto used = [&](const std::string& key) {
        return std::any_of(sessionWindows_.begin(), sessionWindows_.end(),
                           [&key](auto& s){ return s && s->positionKey() == key; });
    };
    if (!used(base)) return base;
    for (int n = 2;; ++n) {
        std::string key = base + "#" + std::to_string(n);
        if (!used(key)) return key;
    }
}

Fl_Window* App::mainWindow() { return profilesWin_ ? profilesWin_->window() : nullptr; }

} // namespace smui
