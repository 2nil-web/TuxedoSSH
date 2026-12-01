#pragma once
#include "data/Store.h"
#include "core/Session.h"
#include <FL/Fl_Window.H>
#include <memory>
#include <string>
#include <vector>

namespace smui {

class ProfilesWindow;
class SessionWindow;
struct LaunchRequest;

class App {
public:
    App();
    ~App();
    void run(int argc, char** argv);
    sm::Store& store() { return store_; }
    sm::Settings& settings() { return settings_; }
    const std::vector<sm::Profile>& profiles() const { return profiles_; }
    void saveProfiles();
    void reloadProfiles();
    void updateSettings(const sm::Settings& s);
    void saveWindowPositions();
    void openProfileEditor(const std::string& id = ""); // empty = new
    void deleteProfile(const std::string& id);
    void duplicateProfile(const std::string& id);
    void connectProfile(const std::string& id, bool debug = false);
    void showProfiles();
    void onSessionClosed(SessionWindow* session);
    Fl_Window* mainWindow();

    // Retourne une clé de géométrie libre pour une nouvelle fenêtre. Les
    // connexions simultanées au même profil ne partagent pas la même clé.
    std::string uniqueSessionKey(const std::string& base) const;

    // Lance la connexion décrite par la ligne de commande. Retourne false si
    // le lancement a été annulé ou a échoué (l'appelant affiche alors la liste).
    bool launch(const LaunchRequest& request);
    void openDocument(const std::string& path);
private:
    bool acquireSecret(const sm::Profile& profile, const std::string& supplied,
                       bool suppliedProvided, std::string& out);
    void removeSession(SessionWindow* session);
    void retranslate();
    sm::Store store_;
    sm::Settings settings_;
    std::vector<sm::Profile> profiles_;
    std::unique_ptr<ProfilesWindow> profilesWin_;
    std::vector<std::unique_ptr<SessionWindow>> sessionWindows_;
    std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
};

} // namespace smui
