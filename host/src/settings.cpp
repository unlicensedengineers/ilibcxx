// The settings store (<instantos/settings.h>): settings-manager's part, inside
// the program. The page a program reads is this process's; the file is shared
// by every Zandex program on this system, read again before each change.

#include "host.hpp"

#include <instantos/settings.h>
#include <timezone.hpp>

namespace host {

namespace {

alignas(4096) is_region gRegion;
char gFile[kMaxPath];
char gText[sizeof(gRegion.text)];   // the store being changed
std::size_t gUsed = 0;
SDL_Mutex* gStoreLock;

// The line of `key` ("key=value\n"): its start, and its length with the '\n'.
bool find_line(const char* key, std::size_t* start, std::size_t* length) {
    const std::size_t n = SDL_strlen(key);
    for (std::size_t at = 0; at < gUsed;) {
        std::size_t end = at;
        while (end < gUsed && gText[end] != '\n') {
            ++end;
        }
        if (end - at > n && SDL_memcmp(gText + at, key, n) == 0 && gText[at + n] == '=') {
            *start = at;
            *length = end + 1 - at;
            return true;
        }
        at = end + 1;
    }
    return false;
}

void remove_line(std::size_t start, std::size_t length) {
    SDL_memmove(gText + start, gText + start + length, gUsed - start - length);
    gUsed -= length;
}

bool get(const char* key, char* value, std::size_t size) {
    std::size_t start = 0;
    std::size_t length = 0;
    if (!find_line(key, &start, &length)) {
        return false;
    }
    const std::size_t skip = SDL_strlen(key) + 1;
    const std::size_t n = length - skip;   // with room for the NUL in the '\n''s place
    SDL_strlcpy(value, gText + start + skip, n < size ? n : size);
    return true;
}

bool remove(const char* key) {
    std::size_t start = 0;
    std::size_t length = 0;
    if (!find_line(key, &start, &length)) {
        return false;
    }
    remove_line(start, length);
    return true;
}

int set(const char* key, const char* value) {
    for (const char* c = key; *c; ++c) {
        if (*c == '=' || *c == '\n') {
            return IS_ERR_INVALID;
        }
    }
    if (SDL_strchr(value, '\n')) {
        return IS_ERR_INVALID;
    }
    char line[IS_KEY_MAX + IS_VALUE_MAX + 2];
    const std::size_t length = static_cast<std::size_t>(SDL_snprintf(line, sizeof(line), "%s=%s\n", key, value));
    std::size_t start = 0;
    std::size_t old = 0;
    const bool there = find_line(key, &start, &old);
    if (gUsed - (there ? old : 0) + length > sizeof(gText)) {
        return IS_ERR_NO_SPACE;
    }
    if (there) {
        remove_line(start, old);
    }
    // The lines are kept sorted by key.
    const std::size_t n = SDL_strlen(key);
    std::size_t at = 0;
    while (at < gUsed) {
        std::size_t equals = at;
        while (gText[equals] != '=' && gText[equals] != '\n') {
            ++equals;
        }
        const std::size_t other = equals - at;
        const int order = SDL_memcmp(gText + at, key, other < n ? other : n);
        if (order > 0 || (order == 0 && other > n)) {
            break;
        }
        while (gText[at++] != '\n') {
        }
    }
    SDL_memmove(gText + at + length, gText + at, gUsed - at);
    SDL_memcpy(gText + at, line, length);
    gUsed += length;
    return IS_OK;
}

void delete_prefix(const char* prefix) {
    const std::size_t n = SDL_strlen(prefix);
    for (std::size_t at = 0; at < gUsed;) {
        std::size_t end = at;
        while (gText[end] != '\n') {
            ++end;
        }
        if (end - at >= n && SDL_memcmp(gText + at, prefix, n) == 0) {
            remove_line(at, end + 1 - at);
        } else {
            at = end + 1;
        }
    }
}

// value as key.0, the others moved down (one copy of each), at most max.
int push(const char* key, const char* value, std::uint32_t max) {
    constexpr int kMost = 50;
    static char items[kMost][IS_VALUE_MAX];
    if (SDL_strlen(key) + 4 >= IS_KEY_MAX) {
        return IS_ERR_TOO_LONG;
    }
    const int most = max == 0 ? 20 : max > kMost ? kMost : static_cast<int>(max);
    int count = 0;
    SDL_strlcpy(items[count++], value, IS_VALUE_MAX);
    char name[IS_KEY_MAX + 8];
    for (int i = 0; i < kMost; ++i) {
        char old[IS_VALUE_MAX];
        SDL_snprintf(name, sizeof(name), "%s.%d", key, i);
        if (!get(name, old, sizeof(old))) {
            continue;
        }
        if (count < most && SDL_strcmp(old, value) != 0) {
            SDL_strlcpy(items[count++], old, IS_VALUE_MAX);
        }
        remove(name);
    }
    for (int i = 0; i < count; ++i) {
        SDL_snprintf(name, sizeof(name), "%s.%d", key, i);
        const int status = set(name, items[i]);
        if (status != IS_OK) {
            return status;
        }
    }
    return IS_OK;
}

void read_file() {
    std::size_t size = 0;
    char* text = gFile[0] ? static_cast<char*>(SDL_LoadFile(gFile, &size)) : nullptr;
    if (!text) {
        return;   // none yet: what is in memory stays
    }
    gUsed = 0;
    // Whole "key=value" lines only, whatever happened to the file.
    for (std::size_t at = 0; at < size;) {
        std::size_t end = at;
        std::size_t equals = 0;
        while (end < size && text[end] != '\n') {
            if (text[end] == '=' && equals == 0) {
                equals = end;
            }
            ++end;
        }
        const std::size_t length = end - at;
        if (end < size && equals > at && equals - at < IS_KEY_MAX && end - equals <= IS_VALUE_MAX &&
            gUsed + length + 1 <= sizeof(gText)) {
            SDL_memcpy(gText + gUsed, text + at, length + 1);
            gUsed += length + 1;
        }
        at = end + 1;
    }
    SDL_free(text);
}

bool write_file() {
    if (!gFile[0]) {
        return false;
    }
    char fresh[kMaxPath + 32];
    SDL_snprintf(fresh, sizeof(fresh), "%s.%llu", gFile, static_cast<unsigned long long>(process_id()));
    if (SDL_SaveFile(fresh, gText, gUsed) && SDL_RenamePath(fresh, gFile)) {
        return true;
    }
    log("the settings were not saved to %s: %s", gFile, SDL_GetError());
    SDL_RemovePath(fresh);
    return false;
}

// Into the page programs read, seq odd meanwhile.
void publish() {
    const std::int32_t seq = gRegion.seq;
    __atomic_store_n(&gRegion.seq, seq + 1, __ATOMIC_SEQ_CST);
    SDL_memcpy(gRegion.text, gText, gUsed);
    gRegion.bytes = static_cast<std::uint32_t>(gUsed);
    __atomic_store_n(&gRegion.seq, seq + 2, __ATOMIC_SEQ_CST);
}

int utc_offset_minutes(std::int64_t unix) {
    SDL_DateTime local = {};
    return SDL_TimeToDateTime(unix * SDL_NS_PER_SECOND, &local, true) ? local.utc_offset / 60 : 0;
}

// This system's time zone as one of Zandex's: the first with the same offset
// in the middle of this January and this July.
const char* system_zone() {
    SDL_Time now = 0;
    SDL_GetCurrentTime(&now);
    const std::int64_t year = std::tz::year_of(now / SDL_NS_PER_SECOND);
    const std::int64_t january = std::tz::days_from_civil(year, 1, 15) * 86400;
    const std::int64_t july = std::tz::days_from_civil(year, 7, 15) * 86400;
    for (const std::tz::Zone& zone : std::tz::kZones) {
        if (std::tz::offset_minutes(zone, january) == utc_offset_minutes(january) &&
            std::tz::offset_minutes(zone, july) == utc_offset_minutes(july)) {
            return zone.name;
        }
    }
    return nullptr;
}

}  // namespace

void settings_start() {
    gStoreLock = SDL_CreateMutex();
    // $ZANDEX_DATA: a folder for the store in place of the user's own.
    const char* given = SDL_getenv("ZANDEX_DATA");
    char* made = given && given[0] ? nullptr : SDL_GetPrefPath("UnlicensedEngineers", "Zandex");
    const char* folder = made ? made : given;
    if (folder && folder[0]) {
        SDL_snprintf(gFile, sizeof(gFile), "%s/settings.conf", folder);
    }
    SDL_free(made);

    gRegion.magic = IS_REGION_MAGIC;
    gRegion.version = IS_VERSION;
    gRegion.persistent = gFile[0] ? 1 : 0;
    read_file();
    char zone[IS_VALUE_MAX];
    if (!get("time.zone", zone, sizeof(zone))) {
        if (const char* name = system_zone()) {
            set("time.zone", name);   // in memory: it follows the system until chosen
        }
    }
    publish();
}

void* settings_region() {
    return &gRegion;
}

std::uint64_t settings_request(const std::IPCMessage* message, void* response, std::uint64_t capacity,
                               std::uint64_t* size) {
    is_request request;
    if (!message || !response || message->size < sizeof(request) || capacity < sizeof(is_reply)) {
        return error(kInvalid);
    }
    SDL_memcpy(&request, message->data, sizeof(request));
    request.key[IS_KEY_MAX - 1] = '\0';
    request.value[IS_VALUE_MAX - 1] = '\0';

    is_reply reply = {};
    reply.status = IS_OK;
    if (request.op == IS_OP_HELLO) {
        reply.handle = std::make_handle(std::HandleType::SharedMemory, 0);
    } else if (request.key[0] == '\0') {
        reply.status = IS_ERR_INVALID;
    } else {
        SDL_LockMutex(gStoreLock);
        read_file();
        switch (request.op) {
        case IS_OP_SET:
            reply.status = set(request.key, request.value);
            break;
        case IS_OP_DELETE:
            reply.status = remove(request.key) ? IS_OK : IS_ERR_NOT_FOUND;
            break;
        case IS_OP_DELETE_PREFIX:
            delete_prefix(request.key);
            break;
        case IS_OP_PUSH:
            reply.status = push(request.key, request.value, request.max);
            break;
        default:
            reply.status = IS_ERR_INVALID;
            break;
        }
        if (reply.status == IS_OK) {
            write_file();
            publish();
        }
        SDL_UnlockMutex(gStoreLock);
    }
    SDL_memcpy(response, &reply, sizeof(reply));
    if (size) {
        *size = sizeof(reply);
    }
    return 0;
}

}  // namespace host
