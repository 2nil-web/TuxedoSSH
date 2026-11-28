#pragma once

// Minimal GNU gettext-compatible runtime for the MSVC build: catalogs are
// generated from po/*.po and embedded in the executable as .mo byte arrays.
// On systems where libintl is available this still uses the standard GNU MO
// format, so the catalogs can also be loaded by regular gettext tools.

#include <string>
#include <vector>

namespace tuxssh {
namespace i18n {

struct LanguageInfo {
    const char* code;       // "system", "en", "fr", "es"
    const char* nativeName; // nom affiché dans les réglages
};

// Selects a catalog from TUXSSH_LANG / LANGUAGE / LC_ALL / LC_MESSAGES / LANG,
// then from the Windows UI locale when no explicit language has been set.
// Safe to call more than once.
void init();

// Applies a saved language. "system" (or an empty code) re-evaluates the
// environment; unknown codes fall back to English. Can be called at any time.
void setLanguage(const char* code);

// Languages shipped with the application, in display order.
std::vector<LanguageInfo> availableLanguages();

// Returns the translated string for msgid, or msgid itself when no catalog
// contains it. The returned pointer is owned by the embedded catalog.
const char* translate(const char* msgid);

// Convenience overload for std::string callers.
std::string translate(const std::string& msgid);

// Short language code currently in use ("en", "fr" or "es").
const char* language();

} // namespace i18n
} // namespace tuxssh

#define TUXSSH_TR(msg) tuxssh::i18n::translate(msg)
#define _(msg) TUXSSH_TR(msg)
