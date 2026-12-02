#pragma once
#include "ui/App.h"
#include "core/Session.h"
#include <optional>
#include "ssh/SshTransport.h"
#include <FL/Fl_Window.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Tabs.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Terminal.H>
#include <FL/Fl_Scroll.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Menu_Button.H>
#include <FL/fl_draw.H>
#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace smui {

class WidgetView;   // forward
class InterpScroll; // forward (défini dans SessionWindow.cpp)

// Fl_Terminal gère déjà la sélection souris et ^A. On intercepte seulement ^C
// pour copier la sélection, ou tout le tampon si rien n'est sélectionné.
class RawTerminal : public Fl_Terminal {
public:
    using Fl_Terminal::Fl_Terminal;
    std::function<void(bool)> onCopy; // true = tout copier
    int handle(int event) override;
};

// Fenêtre hôte : intercepte F12 et le clic droit pour basculer en mode debug.
class SessionHostWindow : public Fl_Double_Window {
public:
    using Fl_Double_Window::Fl_Double_Window;
    std::function<void()> onF12;
    std::function<void()> onF11;
    std::function<void()> onF5;
    std::function<void()> onRightClick;
    std::function<void()> onResize;
    int handle(int event) override;
    void resize(int X, int Y, int W, int H) override {
        Fl_Double_Window::resize(X, Y, W, H);
        if (onResize) onResize();
    }
};

class SessionWindow {
public:
    SessionWindow(App& app, sm::Profile profile, bool debugLaunch = false);
    ~SessionWindow();
    void show();
    void start(const std::string& secret);
    void loadDocumentFile(const std::string& path);
    Fl_Window* window() { return win_; }
    const std::string& positionKey() const { return positionKey_; }
    void setDebugMode(bool on);
    void toggleDebugMode();
    void toggleFullScreen();
    void retranslate();
    void applySettings();
    void saveWindowPosition();
    bool debugMode() const { return debugMode_; }
    bool normalViewVisible() const { return normalView_ && normalView_->visible() != 0; }
    bool tabsVisible() const { return tabs_ && tabs_->visible() != 0; }
    bool normalViewFillsWindow() const {
        return normalView_ && win_ && normalView_->x()==0 && normalView_->y()==0 &&
               normalView_->w()==win_->w() && normalView_->h()==win_->h();
    }
    bool chromeVisible() const {
        return statusBox_ && btnRefresh_ && btnReconnect_ && btnClose_ && input_ && btnSend_ &&
               statusBox_->visible() && btnRefresh_->visible() &&
               btnReconnect_->visible() && btnClose_->visible() &&
               input_->visible() && btnSend_->visible();
    }
private:
    App& app;
    sm::Profile profile;
    bool json5_ = false; // profil > réglage général
    std::string positionKey_;
    sm::WindowPosition savedPos_;
    std::string windowMode_ = "normal";
    std::unique_ptr<sm::SessionModel> model;
    std::unique_ptr<sm::SshTransport> transport;
    std::thread readerThread;
    std::atomic<bool> running{false};
    std::atomic<bool> connected{false};
    std::mutex uiMtx;
    // Les callbacks Fl::awake postés par le thread SSH peuvent arriver après
    // la destruction de la fenêtre : ce drapeau partagé les rend inertes.
    std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
    sm::UiSnapshot pendingSnap;
    std::atomic<bool> snapDirty{false};
    std::atomic<bool> doReconnect{false};
    std::atomic<bool> closeRequested{false};
    std::string lastSecret;
    std::vector<std::string> resetQueue;
    std::map<std::string,std::string> formValues;

    Fl_Window* win_=nullptr;
    Fl_Tabs* tabs_=nullptr;
    Fl_Group* interpGroup_=nullptr;
    InterpScroll* interpScroll_=nullptr;
    Fl_Group* interpInner_=nullptr;
    Fl_Group* rawGroup_=nullptr;
    RawTerminal* terminal_=nullptr;
    Fl_Button* btnCopySel_=nullptr;
    Fl_Button* btnCopyAll_=nullptr;
    Fl_Input* input_=nullptr;
    Fl_Button* btnSend_=nullptr;
    Fl_Button* btnRefresh_=nullptr;
    Fl_Button* btnReconnect_=nullptr;
    Fl_Button* btnClose_=nullptr;
    Fl_Box* statusBox_=nullptr;
    Fl_Group* normalView_=nullptr;
    Fl_Menu_Button* debugMenu_=nullptr;
    bool debugMode_=false;      // true = onglets visibles (mode debug)
    bool debugLaunch_=false;    // lancé via « Debugger connexion »
    bool autoSwitchView_=true;  // bascule automatique selon le résultat de connexion
    bool fullScreen_=false;

    struct PendingExit { bool has=false; sm::ExitKind kind=sm::ExitKind::SESSION; };
    std::atomic<int> exitFlag{0}; // 0 none, 1 session, 2 app

    // Cache du rendu Interprété : un écran n'est reconstruit que si sa
    // signature change. Les widgets conservés gardent ainsi leur état.
    struct RenderedScreen { std::string id; std::string signature; Fl_Group* card=nullptr; int height=0; };
    std::vector<RenderedScreen> renderedScreens;
    std::vector<std::string> renderedRawLines;
    sm::UiSnapshot lastSnap;
    bool lastSnapValid = false;
    int renderedWidth = -1;

    bool json5Enabled() const;
    void connectThread(std::string secret);
    void startConnection(const std::string& secret);
    void reconnect();
    void stopConnection();
    void closeWindow();
    void sendRaw(const std::string& s);
    void sendLine(const std::string& s);
    void copyRaw(bool all);
    void onButton(const sm::Screen& screen, const std::shared_ptr<sm::ButtonW>& b);
    void updateViewport();
    void rebuildInterpreted(const sm::UiSnapshot& snap);
    void resetInterpreted();
    void appendRaw(const std::string& s);
    void setStatus(const std::string& s);
    void applyViewMode();
    int debugMinWidth() const;
    void applyModeMinWidth();
    void layoutChrome();
    static void uiTickCb(void* v);
    static void cbSend(Fl_Widget*, void*);
    static void cbReconnect(Fl_Widget*, void*);
    static void cbClose(Fl_Widget*, void*);
    static void cbCopySel(Fl_Widget*, void*);
    static void cbCopyAll(Fl_Widget*, void*);
    static void cbTabs(Fl_Widget*, void*);
    static void cbDebugMenu(Fl_Widget*, void*);


};

} // namespace smui
