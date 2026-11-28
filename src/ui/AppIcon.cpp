#include "ui/AppIcon.h"
#include <FL/Fl_SVG_Image.H>
#include <FL/Fl_Window.H>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#if defined(_WIN32)
#  include <windows.h>
#  if defined(SSHMASK_EMBEDDED_SVG)
#    include "msvc/resource.h"
#  endif
#else
#  include <unistd.h>
#endif

// Sous Linux, le SVG est lié dans l'exécutable comme un objet ELF binaire
// (généré par "ld -r -b binary"). Ces symboles délimitent les données.
#if defined(__linux__) && defined(SSHMASK_EMBEDDED_SVG)
extern "C" const char _binary_SshMask_svg_start[];
extern "C" const char _binary_SshMask_svg_end[];
#endif

namespace fs = std::filesystem;

namespace smui {
namespace {

std::string executableDir() {
#if defined(_WIN32)
    char path[MAX_PATH];
    DWORD n = GetModuleFileNameA(nullptr, path, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return {};
#else
    char path[4096];
    ssize_t n = readlink("/proc/self/exe", path, sizeof(path) - 1);
    if (n <= 0) return {};
    path[n] = '\0';
#endif
    return fs::path(path).parent_path().string();
}

bool readSvg(const fs::path& path, std::string& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    std::ostringstream ss;
    ss << f.rdbuf();
    out = ss.str();
    return !out.empty();
}

bool readEmbeddedSvg(std::string& out) {
#if defined(_WIN32) && defined(SSHMASK_EMBEDDED_SVG)
    HRSRC r = FindResource(nullptr, MAKEINTRESOURCE(IDR_APP_SVG), RT_RCDATA);
    if (!r) return false;
    HGLOBAL mem = LoadResource(nullptr, r);
    if (!mem) return false;
    DWORD size = SizeofResource(nullptr, r);
    const char* data = static_cast<const char*>(LockResource(mem));
    if (!data || size == 0) return false;
    out.assign(data, data + size);
    return !out.empty();
#elif defined(__linux__) && defined(SSHMASK_EMBEDDED_SVG)
    const char* begin = _binary_SshMask_svg_start;
    const char* end = _binary_SshMask_svg_end;
    if (end <= begin) return false;
    out.assign(begin, end);
    return !out.empty();
#else
    (void)out;
    return false;
#endif
}

} // namespace

void installAppIcon() {
    std::string svg;
    // Le SVG est embarqué dans l'exécutable (ressource Windows ou objet ELF).
    // La lecture depuis le disque ne reste qu'un fallback de dernier recours.
    if (!readEmbeddedSvg(svg)) {
        const std::string dir = executableDir();
        if ((dir.empty() || !readSvg(fs::path(dir) / "SshMask.svg", svg)) &&
            !readSvg("SshMask.svg", svg)) {
            return;
        }
    }

    // Fl_SVG_Image doit être rastérisé avant d'être transmis à FLTK, qui
    // copie les pixels pour les fenêtres créées ensuite.
    Fl_SVG_Image icon(nullptr, reinterpret_cast<const unsigned char*>(svg.data()), svg.size());
    if (icon.fail()) return;
    icon.resize(64, 64);
    Fl_Window::default_icon(&icon);
}

} // namespace smui
