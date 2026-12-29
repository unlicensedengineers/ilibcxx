#include "host.hpp"

namespace host {

namespace {
char gRoot[kMaxPath];

bool is_directory(const char* path) {
    SDL_PathInfo info = {};
    return SDL_GetPathInfo(path, &info) && info.type == SDL_PATHTYPE_DIRECTORY;
}

bool use_root(const char* root) {
    char probe[kMaxPath];
    SDL_snprintf(probe, sizeof(probe), "%s/System/Assets", root);
    if (!is_directory(probe)) {
        return false;
    }
    SDL_strlcpy(gRoot, root, sizeof(gRoot));
    return true;
}
}  // namespace

// The folder holding System/ (fonts, icons, themes): $ZANDEX_ROOT, or the
// program's own (in a macOS bundle, its Resources), or the folder above it.
void find_system_root() {
    const char* given = SDL_getenv("ZANDEX_ROOT");
    if (given && given[0]) {
        if (use_root(given)) {
            return;
        }
        log("ZANDEX_ROOT=%s has no System/Assets", given);
    }
    const char* base = SDL_GetBasePath();
    char path[kMaxPath];
    if (base) {
        if (use_root(base)) {
            return;
        }
        SDL_snprintf(path, sizeof(path), "%s..", base);
        if (use_root(path)) {
            return;
        }
    }
    SDL_strlcpy(gRoot, base ? base : ".", sizeof(gRoot));
    log("no System/Assets beside the program: text and icons will be missing");
}

bool below(const char* path, const char* prefix, const char** rest) {
    const std::size_t length = SDL_strlen(prefix);
    if (SDL_strncmp(path, prefix, length) != 0 || (path[length] != '\0' && path[length] != '/')) {
        return false;
    }
    *rest = path + length;
    return true;
}

bool resolve_system_path(const char* path, char* out, std::size_t size) {
    // Not all of /System: macOS has one of its own.
    static const char* const kOurs[] = { "/System/Assets", "/System/Themes", "/System/Drivers", "/Apps" };
    const char* rest = nullptr;
    for (const char* prefix : kOurs) {
        if (below(path, prefix, &rest)) {
            SDL_snprintf(out, size, "%s%s%s", gRoot, prefix, rest);
            return true;
        }
    }
    return false;
}

}  // namespace host
