#pragma once
#include "core/Json.h"
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace sm {

struct Profile {
    std::string id, name, host, user, keyFile, keyLabel, startCommand, icon;
    int port = 22;
    bool useKey = false;
    int iconColor = -1;
    // Préférence par connexion : absent = suivre le réglage général de JSON5.
    std::optional<bool> json5;
    std::string displayName() const { return name.empty() ? host : name; }
    std::string address() const { return user + "@" + host + ":" + std::to_string(port); }
};

struct WindowPosition {
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;
    bool valid = false;
    // normal, full-screen, maximized-screen, maximized-height ou minimized
    std::string mode = "normal";
};

struct Settings {
    int autoSwitchSeconds = 10;
    bool returnOnJson = true;
    bool json5 = false; // optionnel : le protocole reste en JSON strict par défaut
    int fontSize = 13;
    int ptyCols = 100;
    std::string viewMode = "list";
    std::string language = "system"; // "system" ou l'un des codes embarqués
    WindowPosition mainWindow;
    // Clé = identifiant du profil, ou clé synthétique pour une connexion inline.
    std::map<std::string, WindowPosition> sessionWindows;
};

class Store {
public:
    explicit Store(std::string dir = "");
    std::string dir() const { return baseDir; }
    std::vector<Profile> loadProfiles();
    void saveProfiles(const std::vector<Profile>& list);
    Settings loadSettings();
    void saveSettings(const Settings& s);
    std::string knownHost(const std::string& hostPort);
    void saveKnownHost(const std::string& hostPort, const std::string& value);
    std::pair<std::string,std::string> importKeyFile(const std::string& path);
    std::string readKey(const std::string& name);
    void deleteKey(const std::string& name);
    std::string duplicateKey(const std::string& name);
    std::string exportBackup(const std::vector<Profile>& profiles, bool includeKeys);
    struct ImportResult { std::vector<Profile> profiles; int added=0, skipped=0, keysMissing=0; };
    ImportResult importBackup(const std::string& text, const std::vector<Profile>& existing);

private:
    std::string baseDir;
    std::string keysDir() const;
    std::string profilesPath() const;
    std::string settingsPath() const;
    std::string knownHostsPath() const;
    static std::string readFile(const std::string& path);
    static bool writeFile(const std::string& path, const std::string& content);
    static bool fileExists(const std::string& path);
    static std::string genId();
    std::map<std::string,std::string> readKnownHosts();
    void writeKnownHosts(const std::map<std::string,std::string>& m);
};

} // namespace sm
