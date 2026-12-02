#include "ui/SessionWindow.h"
#include "i18n/I18n.h"
#include "ui/WidgetRender.h"
#include "ui/WindowLimits.h"
#include "core/KeyFormat.h"
#include <FL/Fl.H>
#include <FL/fl_ask.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Scroll.H>
#include <FL/Fl_Pack.H>
#include <FL/Fl_Menu_Button.H>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <sstream>
#include <iostream>

namespace smui {

namespace {
// Page de l'onglet « Brut » : les boutons de copie sont posés un peu plus bas
// que le haut de la page pour ne pas coller à l'en-tête des onglets. Le
// terminal démarre sous cette petite barre d'outils.
constexpr int RAW_PAGE_TOP = 65;
constexpr int RAW_BUTTON_Y = RAW_PAGE_TOP + 10;
constexpr int RAW_TOOLBAR_H = 40;
// La différence entre la zone de travail et la hauteur complète de l'écran
// correspond généralement à la barre des tâches. Une tolérance trop large
// ferait confondre maximized-height et full-height.
constexpr int kScreenEdgeTolerance = 40;
}


// Contexte des callbacks Fl::awake : le thread SSH peut poster un message
// alors que la fenêtre est déjà détruite. Le drapeau partagé permet de
// l'ignorer sans toucher au pointeur SessionWindow.
struct AwakeCtx {
    SessionWindow* win;
    std::shared_ptr<bool> alive;
};

int RawTerminal::handle(int event) {
    if ((event == FL_KEYBOARD || event == FL_SHORTCUT) &&
        (Fl::event_state() & (FL_CTRL | FL_COMMAND))) {
        const int key = Fl::event_key();
        if (key == 'c' || key == 'C') {
            bool all = (Fl::event_state() & FL_SHIFT) != 0;
            if (onCopy) onCopy(all);
            return 1;
        }
    }
    return Fl_Terminal::handle(event);
}

int SessionHostWindow::handle(int event) {
    if ((event == FL_KEYDOWN || event == FL_SHORTCUT) && Fl::event_key() == FL_F + 5) {
        if (onF5) { onF5(); return 1; }
    }
    if ((event == FL_KEYDOWN || event == FL_SHORTCUT) && Fl::event_key() == FL_F + 11) {
        if (onF11) { onF11(); return 1; }
    }
    if ((event == FL_KEYDOWN || event == FL_SHORTCUT) && Fl::event_key() == FL_F + 12) {
        if (onF12) { onF12(); return 1; }
    }
    if (event == FL_PUSH && Fl::event_button() == FL_RIGHT_MOUSE) {
        if (onRightClick) { onRightClick(); return 1; }
    }
    return Fl_Double_Window::handle(event);
}

class InterpScroll : public Fl_Scroll {
public:
    using Fl_Scroll::Fl_Scroll;

    // Fl_Scroll::resize() ne redimensionne PAS ses enfants (documentation FLTK) :
    // la zone interne doit donc suivre la largeur ici, puis les cartes être
    // relayoutées via ce callback.
    std::function<void()> onResize;

    void resize(int X, int Y, int W, int H) override {
        Fl_Scroll::resize(X, Y, W, H);
        if (children() > 0) {
            if (auto* inner = dynamic_cast<Fl_Group*>(child(0)))
                inner->size(W - 20, inner->h());
        }
        if (onResize) onResize();
    }

    void draw() override {
        if (damage() & FL_DAMAGE_SCROLL) damage(FL_DAMAGE_ALL);
        int X=x(), Y=y(), W=w(), H=h();
        fl_push_clip(X, Y, W, H);
        fl_color(color());
        fl_rectf(X, Y, W, H);
        Fl_Scroll::draw();
        fl_pop_clip();
        // keep tab bar clean on X11 scroll damage
        if (parent() && parent()->parent()) parent()->parent()->damage(FL_DAMAGE_CHILD);
    }
};

static long long nowMs() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

// Signature d'un écran : sert à détecter les changements réels entre deux snapshots.
// Les valeurs saisies par l'utilisateur (formValues) en sont volontairement exclues.
namespace {
void sigAdd(std::string& s, const std::string& v) {
    s += std::to_string(v.size()); s += ':'; s += v; s += ';';
}
void sigAdd(std::string& s, const char* v) { sigAdd(s, std::string(v)); }
void sigAdd(std::string& s, bool v) { s += (v ? '1' : '0'); s += ';'; }
void sigAdd(std::string& s, int v) { s += std::to_string(v); s += ';'; }
void sigAdd(std::string& s, double v) {
    std::ostringstream os; os.precision(9); os << v; s += os.str(); s += ';';
}
void sigAddOpt(std::string& s, const std::optional<std::string>& v) {
    if (v) { s += '1'; sigAdd(s, *v); } else s += '0';
}
void sigAddIcon(std::string& s, const std::optional<sm::IconRef>& ic) {
    if (!ic) { s += "I0;"; return; }
    s += "I1;"; sigAdd(s, (int)ic->kind); sigAdd(s, ic->base64); sigAdd(s, ic->data);
}

std::string screenSignature(const sm::Screen& sc) {
    std::string s;
    sigAdd(s, "SCR");
    sigAdd(s, sc.id);
    sigAddOpt(s, sc.title);
    sigAddIcon(s, sc.icon);
    sigAdd(s, (int)sc.widgets.size());

    for (const auto& w : sc.widgets) {
        if (!w) { sigAdd(s, "null"); continue; }
        sigAdd(s, w->type);
        if (auto* p = dynamic_cast<sm::TextW*>(w.get())) {
            sigAdd(s, p->text); sigAdd(s, p->style);
        } else if (dynamic_cast<sm::DividerW*>(w.get())) {
            // rien de plus
        } else if (auto* p = dynamic_cast<sm::TableW*>(w.get())) {
            sigAdd(s, (int)p->columns.size());
            for (auto& c : p->columns) sigAdd(s, c);
            sigAdd(s, (int)p->rows.size());
            for (auto& r : p->rows) {
                sigAdd(s, (int)r.size());
                for (auto& cell : r) sigAdd(s, cell);
            }
        } else if (auto* p = dynamic_cast<sm::KvW*>(w.get())) {
            sigAdd(s, (int)p->items.size());
            for (auto& [k, v] : p->items) { sigAdd(s, k); sigAdd(s, v); }
        } else if (auto* p = dynamic_cast<sm::ButtonW*>(w.get())) {
            sigAdd(s, p->id); sigAdd(s, p->label); sigAddOpt(s, p->send);
            sigAdd(s, p->newline); sigAdd(s, p->style); sigAddOpt(s, p->confirm);
            sigAddIcon(s, p->icon);
        } else if (auto* p = dynamic_cast<sm::InputW*>(w.get())) {
            sigAdd(s, p->id); sigAdd(s, p->label); sigAdd(s, p->placeholder);
            sigAdd(s, p->defaultValue); sigAdd(s, p->secret); sigAdd(s, p->numeric);
        } else if (auto* p = dynamic_cast<sm::SelectW*>(w.get())) {
            sigAdd(s, p->id); sigAdd(s, p->label); sigAdd(s, p->defaultValue);
            sigAdd(s, (int)p->options.size());
            for (auto& o : p->options) { sigAdd(s, o.label); sigAdd(s, o.value); }
        } else if (auto* p = dynamic_cast<sm::CheckboxW*>(w.get())) {
            sigAdd(s, p->id); sigAdd(s, p->label); sigAdd(s, p->defaultValue);
        } else if (auto* p = dynamic_cast<sm::ProgressW*>(w.get())) {
            sigAdd(s, p->label); sigAdd(s, p->text);
            sigAdd(s, p->fraction.has_value());
            if (p->fraction) sigAdd(s, (double)*p->fraction);
        }
        // UnknownW n'a que son type, déjà ajouté.
    }
    return s;
}

// Titre de la fenêtre : le nom de la connexion s'il existe, sinon le host et
// la commande de démarrage (utile pour les connexions inline sans nom).
std::string connectionTitle(const sm::Profile& p) {
    if (!p.name.empty()) return p.name;
    std::string title = p.host.empty() ? _("Connection") : p.host;
    if (!p.startCommand.empty()) {
        title += " - ";
        title += p.startCommand;
    }
    return title;
}

// Clé stable pour mémoriser la position d'une fenêtre de connexion. Les
// profils enregistrés ont un identifiant ; les connexions inline utilisent
// leur adresse (et leur nom éventuel).
std::string sessionPositionKey(const sm::Profile& p) {
    if (!p.id.empty()) return p.id;
    std::string key = "inline:" + p.user + "@" + (p.host.empty() ? "?" : p.host) +
                      ":" + std::to_string(p.port);
    if (!p.name.empty()) key += ":" + p.name;
    return key;
}

#ifndef NOT_MINE
void disp_coord(std::string s, int x, int y, int w, int h) {
    std::cout << s << "(" << x << "," << y << "," << w << "," << h << ")";
}

std::string detectWindowMode(const Fl_Window* w) {
    if (!w) return "normal";

    // FLTK ne renseigne pas d’état iconic : sous Windows, une fenêtre réduite reçoit une géométrie nulle avant sa réapparition.
    if (w->w() <= 0 || w->h() <= 0) return "minimized";

    int sx = 0, sy = 0, sw = 0, sh = 0;
    int wx = 0, wy = 0, ww = 0, wh = 0;
    const int cx = w->x() + w->w() / 2, cy = w->y() + w->h() / 2;
    Fl::screen_xywh(sx, sy, sw, sh, cx, cy);
    Fl::screen_work_area(wx, wy, ww, wh, cx, cy);
    if (sw <= 0 || sh <= 0 || ww <= 0 || wh <= 0) return "normal";

    const int edge_tolerance=40;
    bool full_width=(w->x() <= sx+edge_tolerance && w->w() >= sw-edge_tolerance);
    bool full_height=(w->y() <= sy+edge_tolerance && w->h() >= sh-edge_tolerance);
    bool full_screen=(full_width && full_height);

    bool work_width=(w->x() <= wx+edge_tolerance && w->w() >= ww-edge_tolerance);
    bool work_height=(w->y() <= wy+edge_tolerance && w->h() >= wh-edge_tolerance);
    bool work_screen=(work_width && work_height);

    std::cout << "full_screen:" << full_screen << ", full_width:" << full_width << ", full_height: " << full_height;
    std::cout << "\nwork_screen:" << work_screen << ", work_width:" << work_width << ", work_height: " << work_height;
    disp_coord("\nwin geometry                 ", w->x(), w->y(), w->w(), w->h());
    disp_coord("\nbounding box of the work area", wx, wy, ww, wh);
    disp_coord("\nbounding box of the screen   ", sx, sy, sw, sh);
    std::cout << std::endl;

    if (full_screen || work_screen) return "maximized-screen";
    if (full_height || work_height) return "maximized-height";
    if (full_width  || work_width)  return "maximized-width";

    return "normal";
}
#else
std::string detectWindowMode(const Fl_Window* w) {
    if (!w) return "normal";
    // FLTK ne renseigne pas d’état iconic : sous Windows, une fenêtre réduite
    // reçoit une géométrie nulle avant sa réapparition.
    if (w->w() <= 0 || w->h() <= 0) return "minimized";
    int sx = 0, sy = 0, sw = 0, sh = 0;
    int wx = 0, wy = 0, ww = 0, wh = 0;
    const int cx = w->x() + w->w() / 2, cy = w->y() + w->h() / 2;
    Fl::screen_xywh(sx, sy, sw, sh, cx, cy);
    Fl::screen_work_area(wx, wy, ww, wh, cx, cy);
    if (sw <= 0 || sh <= 0 || ww <= 0 || wh <= 0) return "normal";
    const int left = w->x(), top = w->y();
    const int right = left + w->w(), bottom = top + w->h();
    const bool fullHeight = top <= sy + kScreenEdgeTolerance &&
                            bottom >= sy + sh - kScreenEdgeTolerance;
    const bool workScreen = left <= wx + kScreenEdgeTolerance &&
                            top <= wy + kScreenEdgeTolerance &&
                            right >= wx + ww - kScreenEdgeTolerance &&
                            bottom >= wy + wh - kScreenEdgeTolerance;
    const bool workHeight = top <= wy + kScreenEdgeTolerance &&
                            bottom >= wy + wh - kScreenEdgeTolerance;
    if (fullHeight) return "maximized-height";
    if (workScreen) return "maximized-screen";
    if (workHeight) return "maximized-height";
    return "normal";
}
#endif
} // namespace

bool SessionWindow::json5Enabled() const {
    // Une préférence explicite sur la connexion gagne toujours sur le réglage général.
    return profile.json5.value_or(app.settings().json5);
}

void SessionWindow::applySettings() {
    json5_ = json5Enabled();
    if (model) model->configure(app.settings().autoSwitchSeconds * 1000LL,
                                app.settings().returnOnJson, json5_);
}

SessionWindow::SessionWindow(App& app, sm::Profile profile, bool debugLaunch)
    : app(app), profile(std::move(profile)),
      json5_(this->profile.json5.value_or(app.settings().json5)),
      positionKey_(app.uniqueSessionKey(sessionPositionKey(this->profile))),
      model(std::make_unique<sm::SessionModel>(app.settings().autoSwitchSeconds * 1000LL, app.settings().returnOnJson, json5_, 5000, nowMs)),
      debugMode_(debugLaunch), debugLaunch_(debugLaunch) {

    auto saved = app.settings().sessionWindows.find(positionKey_);
    if (saved != app.settings().sessionWindows.end()) savedPos_ = saved->second;
    windowMode_ = savedPos_.mode;
    bool useSavedSize = savedPos_.valid &&
                        savedPos_.w >= kMinWindowWidth && savedPos_.h >= kMinWindowHeight;
    int W = useSavedSize ? savedPos_.w : 1000;
    int H = useSavedSize ? savedPos_.h : 700;
    // Double buffering : l'onglet Interprété redessine toute sa zone à chaque
    // scroll (damage FL_DAMAGE_ALL), ce qui scintille avec un Fl_Window simple buffer.
    // FLTK ne copie pas le pointeur passé au constructeur : on utilise donc
    // copy_label() avec une std::string locale pour éviter un label pendouillant.
    const std::string title = connectionTitle(this->profile);
    auto* host = new SessionHostWindow(W,H);
    host->copy_label(title.c_str());
    // Fond gris clair commun à toutes les fenêtres. Aucune bordure dessinée
    // en mode normal : la bordure noire n'est ajoutée qu'en mode debug.
    host->color(windowBackground());
    host->box(FL_FLAT_BOX);
    host->size_range(kMinWindowWidth, kMinWindowHeight);
    host->onF12 = [this]{ toggleDebugMode(); };
    host->onF11 = [this]{ toggleFullScreen(); };
    host->onF5  = [this]{ reconnect(); };
    host->onRightClick = [this]{ if (debugMenu_) debugMenu_->popup(); };
    win_ = host;
    host->onResize = [this]{ layoutChrome(); };

    statusBox_ = new Fl_Box(10,10,W-20,25,_("Disconnected"));
    statusBox_->align(FL_ALIGN_LEFT|FL_ALIGN_INSIDE);
    btnRefresh_ = new Fl_Button(W-348,10,110,25,_("Refresh")); btnRefresh_->callback(cbReconnect,this);
    btnRefresh_->tooltip(_("Restart the connection (F5)"));
    btnReconnect_ = new Fl_Button(W-230,10,110,25,_("Reconnect")); btnReconnect_->callback(cbReconnect,this); btnReconnect_->deactivate();
    btnClose_ = new Fl_Button(W-110,10,100,25,_("Close")); btnClose_->callback(cbClose,this);

    // Vue « normale » : uniquement l'onglet Interprété, sans barre d'onglets.
    normalView_ = new Fl_Group(10,40,W-20,H-90);
    normalView_->box(FL_NO_BOX);
    normalView_->color(windowBackground());
    normalView_->end();

    tabs_ = new Fl_Tabs(10,40,W-20,H-90);
    tabs_->color(windowBackground());
    interpGroup_ = new Fl_Group(10,65,W-20,H-115,_("Interpreted"));
    interpGroup_->clip_children(1);
    interpGroup_->color(windowBackground());
    interpScroll_ = new InterpScroll(10,65,W-20,H-115);
    interpScroll_->box(FL_NO_BOX);
    interpScroll_->color(windowBackground());
    interpInner_ = new Fl_Group(10,65,W-40,100);
    interpInner_->box(FL_NO_BOX);
    interpInner_->color(windowBackground());
    interpInner_->end();
    interpScroll_->end();
    // VERTICAL = barre verticale seulement si le contenu dépasse la zone visible.
    interpScroll_->type(Fl_Scroll::VERTICAL);
    interpScroll_->onResize = [this] {
        if (lastSnapValid) rebuildInterpreted(lastSnap);
    };
    interpGroup_->end();
    interpGroup_->resizable(interpScroll_);

    rawGroup_ = new Fl_Group(10,65,W-20,H-115,_("Raw"));
    rawGroup_->color(windowBackground());
    btnCopySel_ = new Fl_Button(10, RAW_BUTTON_Y, 150, 24, _("Copy selection"));
    btnCopySel_->callback(cbCopySel,this);
    btnCopySel_->tooltip(_("Copies the mouse selection (Ctrl+C)"));
    btnCopyAll_ = new Fl_Button(166, RAW_BUTTON_Y, 105, 24, _("Copy all"));
    btnCopyAll_->callback(cbCopyAll,this);
    btnCopyAll_->tooltip(_("Copies the whole Raw tab (Ctrl+Shift+C)"));
    terminal_ = new RawTerminal(10, RAW_PAGE_TOP + RAW_TOOLBAR_H, W-20, H-115-RAW_TOOLBAR_H);
    terminal_->ansi(true);
    terminal_->textfont(FL_COURIER);
    terminal_->textsize(app.settings().fontSize);
    terminal_->tooltip(_("Select text with the mouse, then Ctrl+C"));
    terminal_->scrollbar->hide(); // affiché seulement s'il y a du scrollback
    terminal_->onCopy = [this](bool all){ copyRaw(all); };
    rawGroup_->end();
    rawGroup_->resizable(terminal_);

    tabs_->end();
    tabs_->resizable(interpGroup_);
    tabs_->callback(cbTabs,this);

    input_ = new Fl_Input(10,H-45,W-120,30);
    input_->when(FL_WHEN_ENTER_KEY_ALWAYS);
    input_->callback(cbSend, this);
    btnSend_ = new Fl_Button(W-105,H-45,95,30,_("Send")); btnSend_->callback(cbSend,this);

    // Menu contextuel (clic droit) : « Mode debug » / « Mode normal ».
    debugMenu_ = new Fl_Menu_Button(0,0,0,0);
    debugMenu_->type(Fl_Menu_Button::POPUP3);
    debugMenu_->add(_("Debug mode"), 0, cbDebugMenu, this);
    // Fl_Menu_::add() garde le tableau dans un buffer global tant que
    // menu_end() n'est pas appelé. Le rendre privé évite qu'une seconde
    // fenêtre réutilise ce buffer et double-libère ses chaînes.
    debugMenu_->menu_end();

    win_->end();
    win_->callback([](Fl_Widget*,void*v){ ((SessionWindow*)v)->closeWindow(); }, this);
    applyViewMode();

    Fl::add_timeout(0.08, uiTickCb, this);
}

SessionWindow::~SessionWindow() {
    *alive_ = false; // rend inertes les callbacks Fl::awake déjà postés
    Fl::remove_timeout(uiTickCb, this);
    stopConnection();
    delete win_;
}

void SessionWindow::closeWindow() {
    app.saveWindowPositions();
    closeRequested = true;
    stopConnection();
    win_->hide();
    app.onSessionClosed(this);
}

void SessionWindow::show() {
    const bool frameless = windowMode_ == "full-screen";
    win_->border(frameless ? 0 : 1);
    win_->show();
    if (savedPos_.valid) {
        win_->position(savedPos_.x, savedPos_.y);
        if (windowMode_ == "full-screen") {
            fullScreen_ = true;
            win_->fullscreen();
        } else if (windowMode_ == "maximized-screen") {
            win_->maximize();
        } else if (windowMode_ == "maximized-height") {
            int sx = 0, sy = 0, sw = 0, sh = 0;
            Fl::screen_work_area(sx, sy, sw, sh, savedPos_.x + savedPos_.w / 2,
                                 savedPos_.y + savedPos_.h / 2);
            if (sw > 0 && sh > 0) {
                const int width = std::max(kMinWindowWidth, savedPos_.w);
                win_->resize(savedPos_.x, sy, width, sh);
            }

        }
        if (windowMode_ == "minimized") win_->iconize();
    }
    updateViewport();
}

void SessionWindow::toggleFullScreen() {
    if (!win_) return;
    if (fullScreen_) {
        fullScreen_ = false;
        win_->border(1);
        if (savedPos_.valid)
            win_->fullscreen_off(savedPos_.x, savedPos_.y, savedPos_.w, savedPos_.h);
        windowMode_ = "normal";
        return;
    }
    fullScreen_ = true;
    windowMode_ = "full-screen";
    win_->border(0);
    win_->fullscreen();
}


void SessionWindow::saveWindowPosition() {
    if (!win_) return;
    const std::string mode = detectWindowMode(win_);
    windowMode_ = mode;
    std::cout << " ==> Mode: " << mode << std::endl;

    if (mode == "normal") {
        savedPos_.x = win_->x();
        savedPos_.y = win_->y();
        savedPos_.w = win_->w();
        savedPos_.h = win_->h();
        savedPos_.valid = true;
        app.settings().sessionWindows[positionKey_] = savedPos_;
    } else if (mode == "maximized-screen") {
      savedPos_.mode = mode;
      app.settings().sessionWindows[positionKey_] = savedPos_;
    }
}

void SessionWindow::updateViewport() {
    if (!model || !win_) return;
    for (auto& r : model->setViewport(win_->w(), win_->h())) sendRaw(r);
    {
        std::lock_guard<std::mutex> lk(uiMtx);
        pendingSnap = model->snapshot();
        snapDirty = true;
    }
    Fl::awake([](void*){ /* tick picks it up */ }, this);
}
void SessionWindow::start(const std::string& secret) { startConnection(secret); }

void SessionWindow::loadDocumentFile(const std::string& path) {
    auto result = model->loadFile(path);
    for (auto& r : result.replies) {
        if (!r.empty() && r[0] == '{') sendRaw(r); // Réponses protocole (rare en mode fichier)
    }
    if (result.exit && *result.exit == sm::ExitKind::APP) { closeWindow(); return; }
    if (result.exit && *result.exit == sm::ExitKind::SESSION) setStatus(_("Document closed"));
    {
        std::lock_guard<std::mutex> lk(uiMtx);
        pendingSnap = model->snapshot();
        snapDirty = true;
    }
    Fl::awake([](void*){ /* tick picks it up */ }, this);
}

void SessionWindow::layoutChrome() {
    if (!win_) return;
    const int W = win_->w();
    const int H = win_->h();

    if (statusBox_) statusBox_->resize(10, 10, std::max(20, W - 20), 25);

    // Barre supérieure : largeur fixe selon le libellé, ancrée à droite.
    int right = W - 10;
    auto placeRight = [&](Fl_Button* b, int minW) {
        if (!b) return;
        const int w = fittedButtonWidth(b, minW);
        right -= w;
        b->resize(right, 10, w, 25);
        right -= 8;
    };
    placeRight(btnClose_, 90);
    placeRight(btnReconnect_, 95);
    placeRight(btnRefresh_, 95);

    // Ligne de saisie : le bouton garde sa taille, le champ prend le reste.
    int sendW = 0;
    if (btnSend_) {
        sendW = fittedButtonWidth(btnSend_, 80);
        btnSend_->resize(W - 10 - sendW, H - 45, sendW, 30);
    }
    if (input_)
        input_->resize(10, H - 45, std::max(20, W - sendW - 30), 30);

    // Barre d'outils de l'onglet Brut.
    if (btnCopySel_) {
        const int w = fittedButtonWidth(btnCopySel_, 130);
        btnCopySel_->resize(10, RAW_BUTTON_Y, w, 24);
        if (btnCopyAll_) {
            const int w2 = fittedButtonWidth(btnCopyAll_, 90);
            btnCopyAll_->resize(10 + w + 8, RAW_BUTTON_Y, w2, 24);
        }
    }
}

// Largeur minimale du mode debug : le libellé d'état et les trois boutons de
// droite doivent rester entièrement visibles, sans se chevaucher.
int SessionWindow::debugMinWidth() const {
    if (!statusBox_ || !btnRefresh_ || !btnReconnect_ || !btnClose_)
        return kMinWindowWidth;

    const int labelW = std::max(fittedTextWidth(statusBox_, _("Connected"), 0),
                                fittedTextWidth(statusBox_, _("Disconnected"), 0));
    int need = 10 + std::max(70, labelW + 20) + 12;
    need += fittedButtonWidth(btnRefresh_, 95) + 8;
    need += fittedButtonWidth(btnReconnect_, 95) + 8;
    need += fittedButtonWidth(btnClose_, 90) + 10;
    return need;
}

void SessionWindow::applyModeMinWidth() {
    if (!win_) return;
    if (!debugMode_) {
        win_->size_range(kMinWindowWidth, kMinWindowHeight);
        return;
    }
    const int need = std::max(kMinWindowWidth, debugMinWidth());
    win_->size_range(need, kMinWindowHeight);
    if (win_->w() < need)
        win_->resize(win_->x(), win_->y(), need, win_->h());
}

void SessionWindow::applyViewMode() {
    if (!win_ || !interpScroll_ || !normalView_ || !interpGroup_) return;

    // En mode debug, la fenêtre doit être assez large pour le libellé d'état
    // et les trois boutons de droite. On agrandit avant de lire la géométrie.
    applyModeMinWidth();

    const int W = win_->w();
    const int H = win_->h();

    Fl_Group* current = static_cast<Fl_Group*>(interpScroll_->parent());
    Fl_Group* desired = debugMode_ ? static_cast<Fl_Group*>(interpGroup_) : normalView_;
    if (current != desired) {
        if (current) current->remove(interpScroll_);
        desired->add(interpScroll_);
    }
    desired->resizable(interpScroll_);

    // FLTK mémorise la géométrie des enfants lors du premier resize. Déplacer
    // interpScroll_ entre les deux vues sans purger ces dimensions décale les
    // enfants au redimensionnement suivant. On repart donc de la géométrie
    // courante avant toute modification manuelle.
    win_->init_sizes();
    normalView_->init_sizes();
    tabs_->init_sizes();
    interpGroup_->init_sizes();
    rawGroup_->init_sizes();
    interpScroll_->init_sizes();

    if (debugMode_) {
        // Mode debug : on retrouve la barre d'onglets et tous les contrôles.
        win_->box(FL_BORDER_BOX);
        layoutChrome();
        statusBox_->show(); btnRefresh_->show(); btnReconnect_->show(); btnClose_->show();
        input_->show(); btnSend_->show();

        normalView_->resize(10,40,W-20,H-90);
        tabs_->resize(10,40,W-20,H-90);
        interpScroll_->resize(10,65,W-20,H-115);
        terminal_->resize(10, RAW_PAGE_TOP + RAW_TOOLBAR_H, W-20, H-115-RAW_TOOLBAR_H);
        tabs_->show();
        normalView_->hide();
        win_->resizable(tabs_);
        tabs_->value(interpGroup_);
    } else {
        // Mode normal : uniquement le rendu Interprété, sans label, sans
        // boutons et sans zone de saisie.
        win_->box(FL_FLAT_BOX);
        statusBox_->hide(); btnRefresh_->hide(); btnReconnect_->hide(); btnClose_->hide();
        input_->hide(); btnSend_->hide();
        if (win_->shown()) Fl::focus(win_);

        normalView_->resize(0,0,W,H);
        tabs_->hide();
        normalView_->show();
        interpScroll_->resize(0,0,W,H);
        win_->resizable(normalView_);
    }

    // La géométrie finale devient la référence pour les prochains resize.
    win_->init_sizes();
    normalView_->init_sizes();
    tabs_->init_sizes();
    interpGroup_->init_sizes();
    rawGroup_->init_sizes();
    interpScroll_->init_sizes();

    updateViewport();
    if (lastSnapValid) rebuildInterpreted(lastSnap);

    // Les cartes sont reconstruites seulement quand leur contenu change : on
    // reapplique donc leur style ici, y compris quand rebuildInterpreted()
    // n'a rien eu à faire lors d'une simple bascule de mode.
    for (auto& e : renderedScreens) {
        if (!e.card) continue;
        e.card->box(debugMode_ ? FL_BORDER_BOX : FL_NO_BOX);
        e.card->color(windowBackground());
        e.card->redraw();
    }

    // replace() libère l'ancienne chaîne allouée par add(). Une affectation
    // directe de Fl_Menu_Item::label() provoquerait un free() sur un littéral.
    if (debugMenu_ && debugMenu_->size() > 0)
        debugMenu_->replace(0, debugMode_ ? _("Normal mode") : _("Debug mode"));

    interpScroll_->damage(FL_DAMAGE_ALL);
    win_->redraw();
}

void SessionWindow::setDebugMode(bool on) {
    if (debugMode_ == on) return;
    debugMode_ = on;
    applyViewMode();
}

void SessionWindow::toggleDebugMode() {
    autoSwitchView_ = false; // intervention manuelle : plus de bascule auto
    setDebugMode(!debugMode_);
}

void SessionWindow::retranslate() {
    if (!win_) return;
    const std::string title = connectionTitle(profile);
    win_->copy_label(title.c_str());
    if (statusBox_) setStatus(connected ? _("Connected") : _("Disconnected"));
    if (btnRefresh_) {
        btnRefresh_->copy_label(_("Refresh"));
        btnRefresh_->copy_tooltip(_("Restart the connection (F5)"));
    }
    if (btnReconnect_) btnReconnect_->copy_label(_("Reconnect"));
    if (btnClose_) btnClose_->copy_label(_("Close"));
    if (interpGroup_) interpGroup_->copy_label(_("Interpreted"));
    if (rawGroup_) rawGroup_->copy_label(_("Raw"));
    if (btnCopySel_) {
        btnCopySel_->copy_label(_("Copy selection"));
        btnCopySel_->copy_tooltip(_("Copies the mouse selection (Ctrl+C)"));
    }
    if (btnCopyAll_) {
        btnCopyAll_->copy_label(_("Copy all"));
        btnCopyAll_->copy_tooltip(_("Copies the whole Raw tab (Ctrl+Shift+C)"));
    }
    if (terminal_) terminal_->copy_tooltip(_("Select text with the mouse, then Ctrl+C"));
    if (btnSend_) btnSend_->copy_label(_("Send"));
    if (debugMenu_ && debugMenu_->size() > 0)
        debugMenu_->replace(0, debugMode_ ? _("Normal mode") : _("Debug mode"));
    applyModeMinWidth();
    layoutChrome();
    win_->redraw();
}

void SessionWindow::cbDebugMenu(Fl_Widget*, void* v) {
    ((SessionWindow*)v)->toggleDebugMode();
}

void SessionWindow::startConnection(const std::string& secret) {
    stopConnection();
    lastSecret = secret;
    // Un lancement normal repart en vue « Interprété seul » ; un échec
    // repassera en mode debug pour laisser voir le flux brut.
    if (autoSwitchView_ && !debugLaunch_) setDebugMode(false);
    json5_ = json5Enabled();
    model = std::make_unique<sm::SessionModel>(app.settings().autoSwitchSeconds * 1000LL, app.settings().returnOnJson, json5_, 5000, nowMs);
    // Le nouveau modèle n'est plus celui référencé par les BtnData des cartes :
    // on repart d'un rendu Interprété vierge.
    resetInterpreted();
    running = true;
    connected = false;
    setStatus(_("Connecting..."));
    readerThread = std::thread([this, secret]{ connectThread(secret); });
}

void SessionWindow::stopConnection() {
    running = false;
    if (transport) transport->close();
    if (readerThread.joinable()) readerThread.join();
    transport.reset();
    connected = false;
}

void SessionWindow::connectThread(std::string secret) {
    try {
        std::string keyPem;
        if (profile.useKey) keyPem = app.store().readKey(profile.keyFile);
        auto verify = [this](const sm::HostKeyInfo& info)->bool {
            std::string hostPort = info.host + ":" + std::to_string(info.port);
            std::string known = app.store().knownHost(hostPort);
            // We need raw key for persistence; SshTransport gives fingerprint. Simplify: accept and store fingerprint? 
            // For now, auto-accept first, reject changed - better prompt on main thread.
            // Use Fl::awake to prompt. Simpler: accept if no known, reject if changed.
            if (known.empty()) { app.store().saveKnownHost(hostPort, info.fingerprint); return true; }
            if (known == info.fingerprint) return true;
            // changed - reject for safety in this simple impl
            return false;
        };
        auto t = std::make_unique<sm::SshTransport>(profile.host, profile.port, profile.user, keyPem, secret,
                                                     app.settings().ptyCols, 30, verify);
        t->open();
        transport = std::move(t);
        connected = true;
        model->onConnected();
        { std::lock_guard<std::mutex> lk(uiMtx); snapDirty = true; pendingSnap = model->snapshot(); }
        auto* okCtx = new AwakeCtx{this, alive_};
        Fl::awake([](void*v){ auto*c=(AwakeCtx*)v; if (*c->alive) { c->win->setStatus(_("Connected")); c->win->btnReconnect_->deactivate(); } delete c; }, okCtx);

        if (!profile.startCommand.empty()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(300));
            transport->write(profile.startCommand + "\n");
        }

        char buf[8192];
        int ticks = 0;
        while (running) {
            int n = transport->read(buf, sizeof(buf));
            if (n < 0) break;
            auto res = model->feed(buf, n);
            for (auto& r : res.replies) transport->write(r);
            for (auto& rs : res.resetScreens) {
                std::string prefix = rs + "/";
                for (auto it=formValues.begin(); it!=formValues.end();) { if (it->first.rfind(prefix,0)==0) it=formValues.erase(it); else ++it; }
            }
            if (res.exit) { exitFlag = (res.exit == sm::ExitKind::APP) ? 2 : 1; running = false; }
            {
                std::lock_guard<std::mutex> lk(uiMtx);
                pendingSnap = model->snapshot();
                snapDirty = true;
            }
            Fl::awake([](void*){ /* tick picks it up */ }, this);
            ticks++;
            if (ticks % 200 == 0) transport->keepAlive();
        }
        auto* closedCtx = new AwakeCtx{this, alive_};
        Fl::awake([](void*v){ auto*c=(AwakeCtx*)v; if (*c->alive) { c->win->setStatus(_("Session closed")); c->win->btnReconnect_->activate(); c->win->connected=false; } delete c; }, closedCtx);
    } catch (const std::exception& e) {
        std::string msg = e.what();
        (void)0;
        // store message via static - simpler: use pair
        struct Msg { SessionWindow* s; std::shared_ptr<bool> alive; std::string m; };
        auto* m = new Msg{this, alive_, msg};
        Fl::awake([](void*v){ auto*m=(Msg*)v; if (*m->alive) {
                                  m->s->setStatus(std::string(_("Error: "))+m->m); m->s->btnReconnect_->activate();
                                  if (m->s->autoSwitchView_ && !m->s->debugLaunch_) m->s->setDebugMode(true);
                              } delete m; }, m);
    }
    connected = false;
}

void SessionWindow::sendRaw(const std::string& s) { if (transport && connected) transport->write(s); model->userActivity(); }
void SessionWindow::sendLine(const std::string& s) { sendRaw(s + "\n"); }

void SessionWindow::setStatus(const std::string& s) { if (statusBox_) { statusBox_->copy_label(s.c_str()); statusBox_->redraw(); } }

void SessionWindow::uiTickCb(void* v) {
    auto* s = (SessionWindow*)v;
    if (s->closeRequested) return;
    s->model->tick();
    bool dirty = s->snapDirty.exchange(false);
    if (s->model->consumeDirty()) dirty = true;
    int ef = s->exitFlag.exchange(0);
    if (ef == 2) { s->closeWindow(); return; }
    if (ef == 1) { s->stopConnection(); s->setStatus(_("Session closed by the server")); s->btnReconnect_->activate(); }

    if (dirty) {
        sm::UiSnapshot snap;
        { std::lock_guard<std::mutex> lk(s->uiMtx); snap = s->pendingSnap; }
        if (snap.version == 0) snap = s->model->snapshot();
        // Onglet Brut : ne toucher au Fl_Terminal que si son contenu a changé.
        std::vector<std::string> rawLines;
        rawLines.reserve(snap.lines.size());
        for (auto& l : snap.lines) rawLines.push_back(l.plain());
        if (rawLines != s->renderedRawLines) {
            // Le cas normal est un simple ajout en fin de flux. Ajouter seulement
            // les nouvelles lignes garde la sélection et le scroll de l'utilisateur.
            bool isAppend = rawLines.size() >= s->renderedRawLines.size();
            for (std::size_t i = 0; isAppend && i < s->renderedRawLines.size(); ++i) {
                if (rawLines[i] != s->renderedRawLines[i]) isAppend = false;
            }
            if (isAppend) {
                for (std::size_t i = s->renderedRawLines.size(); i < rawLines.size(); ++i) {
                    s->terminal_->append(rawLines[i].c_str());
                    s->terminal_->append("\n");
                }
            } else {
                s->terminal_->clear();
                s->terminal_->clear_history();
                for (auto& plain : rawLines) {
                    s->terminal_->append(plain.c_str());
                    s->terminal_->append("\n");
                }
            }
            s->renderedRawLines.swap(rawLines);
        }
        if (snap.tab == sm::ViewTab::RAW) s->tabs_->value(s->rawGroup_);
        else s->tabs_->value(s->interpGroup_);
        s->rebuildInterpreted(snap);
    }
    bool needRawScroll = s->terminal_->history_use() > 0;
    if (needRawScroll != (s->terminal_->scrollbar->visible() != 0)) {
        if (needRawScroll) s->terminal_->scrollbar->show();
        else s->terminal_->scrollbar->hide();
        s->terminal_->redraw();
    }
    Fl::repeat_timeout(0.08, uiTickCb, v);
}

void SessionWindow::rebuildInterpreted(const sm::UiSnapshot& snap) {
    lastSnap = snap; // gardé pour pouvoir reflow lors d'un resize sans nouveau snapshot
    lastSnapValid = true;
    int X = interpScroll_->x() + 5;
    int Y0 = interpScroll_->y() + 5;
    int W = interpScroll_->w() - 25;
    if (W < 10) W = 10;

    std::vector<RenderedScreen> desired;
    desired.reserve(snap.screens.size());
    for (const auto& sc : snap.screens)
        desired.push_back(RenderedScreen{sc.id, screenSignature(sc), nullptr, 0});

    // Rien n'a changé dans l'onglet Interprété (par ex. seulement du texte brut
    // reçu) : ne toucher ni aux widgets ni au scroll.
    bool unchanged = (renderedWidth == W && renderedScreens.size() == desired.size());
    if (unchanged) {
        for (size_t i = 0; i < desired.size(); ++i) {
            if (renderedScreens[i].id != desired[i].id ||
                renderedScreens[i].signature != desired[i].signature) {
                unchanged = false;
                break;
            }
        }
    }
    if (unchanged) return;

    const int sx = interpScroll_->xposition();
    const int sy = interpScroll_->yposition();

    // Détache les cartes existantes sans les détruire pour pouvoir les réutiliser.
    std::map<std::string, RenderedScreen> oldById;
    for (auto& e : renderedScreens) {
        if (e.card) interpInner_->remove(e.card);
        oldById[e.id] = e;
    }

    interpInner_->resize(interpScroll_->x(), interpScroll_->y(), interpScroll_->w()-20, 10000);
    interpInner_->begin();
    int y = Y0;
    int contentBottom = Y0;
    for (size_t i = 0; i < snap.screens.size(); ++i) {
        const auto& sc = snap.screens[i];
        auto& d = desired[i];
        auto it = oldById.find(d.id);
        // La largeur influence la mise en page : en cas de redimensionnement on
        // reconstruit complètement la carte au lieu de simplement la déplacer.
        bool reuse = (renderedWidth == W && it != oldById.end() &&
                      it->second.signature == d.signature && it->second.card != nullptr);

        Fl_Group* card = nullptr;
        int h = 0;
        if (reuse) {
            card = it->second.card;
            h = it->second.height;
            card->resize(X, y, W, h);
            interpInner_->add(card);
            it->second.card = nullptr; // conservée : ne pas supprimer ensuite
        } else {
            h = renderScreen(interpInner_, sc, X, y, W, [this, sc](auto b){
                sm::Screen scr = sc;
                onButton(scr, b);
            }, *model, formValues, [this, sc](const std::string& id, const std::string& v,
                                             bool commit, bool focused) {
                std::vector<std::string> replies;
                if (focused) replies = model->focusEvent(sc.id, id, true);
                else if (commit) replies = model->commitValue(sc.id, id, v);
                else { formValues[sm::Responses::valueKey(sc.id, id)] = v; replies = model->setValue(sc.id, id, v); }
                for (auto& r : replies) sendRaw(r);
                {
                    std::lock_guard<std::mutex> lk(uiMtx);
                    pendingSnap = model->snapshot();
                    snapDirty = true;
                }
                Fl::awake([](void*){ /* tick picks it up */ }, this);
            });
            int last = interpInner_->children() - 1;
            if (last >= 0) card = dynamic_cast<Fl_Group*>(interpInner_->child(last));
        }
        d.card = card;
        d.height = h;
        contentBottom = y + h - kScreenCardPadding;
        y += h + 10;
    }
    interpInner_->end();

    // Supprime les cartes des écrans disparus ou dont le contenu a changé.
    for (auto& kv : oldById) if (kv.second.card) delete kv.second.card;

    interpInner_->resizable(nullptr);
    // La barre de défilement n'apparaît que lorsque le bas de la fenêtre arrive
    // à moins de 6 px sous le dernier élément de la dernière carte. Auparavant
    // la marge interne de la carte et l'espace entre cartes comptaient aussi,
    // ce qui la faisait apparaître trop tôt.
    const int bottomGap = 6;
    interpInner_->size(interpScroll_->w()-20,
                       std::max(100, contentBottom - interpScroll_->y() + bottomGap));
    interpInner_->init_sizes();
    interpScroll_->init_sizes();
    interpScroll_->scroll_to(sx, sy); // restaure la position après init_sizes()

    renderedScreens.swap(desired);
    renderedWidth = W;
    interpScroll_->damage(FL_DAMAGE_ALL);
    interpScroll_->redraw();
}

void SessionWindow::resetInterpreted() {
    if (interpInner_) interpInner_->clear();
    renderedScreens.clear();
    renderedRawLines.clear();
    lastSnap = sm::UiSnapshot{};
    lastSnapValid = false;
    renderedWidth = -1;
    if (interpScroll_) interpScroll_->scroll_to(0, 0);
}

void SessionWindow::onButton(const sm::Screen& screen, const std::shared_ptr<sm::ButtonW>& b) {
    // Le cœur applique les handlers (tuxjson) avant l'action par défaut.
    for (auto& reply : model->onButton(screen.id, b->id)) sendRaw(reply);
    {
        std::lock_guard<std::mutex> lk(uiMtx);
        pendingSnap = model->snapshot();
        snapDirty = true;
    }
    Fl::awake([](void*){ /* tick picks it up */ }, this);
}

void SessionWindow::copyRaw(bool all) {
    std::string text;
    if (!all) {
        const int len = terminal_->selection_text_len();
        const char* selected = terminal_->selection_text();
        if (selected) {
            if (len > 0) text.assign(selected, static_cast<std::size_t>(len));
            std::free(const_cast<char*>(selected)); // FLTK alloue même pour ""
        }
    }
    bool copiedAll = all;
    if (text.empty()) {
        for (const auto& line : renderedRawLines) { text += line; text += '\n'; }
        copiedAll = true;
    }
    if (text.empty()) { setStatus(_("Nothing to copy")); return; }
    Fl::copy(text.c_str(), static_cast<int>(text.size()), 1);
    setStatus(copiedAll ? _("Raw copied to clipboard")
                        : _("Selection copied to clipboard"));
}

void SessionWindow::cbSend(Fl_Widget*, void* v) {
    auto* s=(SessionWindow*)v;
    const char* t = s->input_->value();
    if (t && *t) { s->sendLine(t); s->input_->value(""); }
    s->win_->focus(s->input_);
}
void SessionWindow::reconnect() { startConnection(lastSecret); }
void SessionWindow::cbReconnect(Fl_Widget*, void* v) { ((SessionWindow*)v)->reconnect(); }
void SessionWindow::cbClose(Fl_Widget*, void* v) { ((SessionWindow*)v)->closeWindow(); }
void SessionWindow::cbCopySel(Fl_Widget*, void* v) { ((SessionWindow*)v)->copyRaw(false); }
void SessionWindow::cbCopyAll(Fl_Widget*, void* v) { ((SessionWindow*)v)->copyRaw(true); }
void SessionWindow::cbTabs(Fl_Widget*, void* v) {
    auto* s = (SessionWindow*)v;
    if (s->tabs_->value() == s->rawGroup_) s->terminal_->take_focus();
}

} // namespace smui
