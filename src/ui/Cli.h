#pragma once
#include "data/Store.h"
#include <string>
#include <vector>

namespace smui {

// Résultat de l'analyse de la ligne de commande.
struct LaunchRequest {
    enum class Kind { None, Help, Version, List, Error, Profile, Inline, Document };

    std::string documentPath; // --document : fichier JSON/JSON5 à afficher sans connexion


    Kind kind = Kind::None;
    std::string message;   // utilisé pour Help / Version / List / Error
    bool error = false;

    std::string profileId; // Kind::Profile (vide pour une connexion inline)
    sm::Profile profile;   // profil à ouvrir, avec surcharges éventuelles
    std::string secret;    // mot de passe / phrase secrète fourni en ligne
    bool secretProvided = false;
    std::string keyPath;   // --key : fichier de clé à importer avant connexion
    bool keyProvided = false;
    // --json5 / --no-json5 : surcharge cette session seulement, sans écrire les réglages.
    bool json5Provided = false;
    bool json5 = false;
};

LaunchRequest parseCommandLine(int argc, char** argv, const std::vector<sm::Profile>& profiles);

// Affiche un message CLI : fenêtre FLTK sous Windows (interface graphique),
// stdout sous Linux.
void showCliMessage(const LaunchRequest& request);

} // namespace smui
