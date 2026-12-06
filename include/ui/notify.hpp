// Notifications for the desktop's notification centre (Figma "Screens ·
// Shell", 06 Notifications & calendar). Each one is kept in the settings
// store under its account, a key a field (values are at most 184 bytes):
//   user.NAME.notify.ids.0 ...           the ids, newest first (at most 30)
//   user.NAME.notify.<id>.app|icon|title|body|status|action|run|time
//   user.NAME.notify.unread              how many came since the centre was
//                                        last opened (the bell's badge)
// (root's are notify.* without the user part.) The desktop trusts none of
// it: the icon must be a plain icon name, the button only opens an installed
// app by name.
//
//   ui::notify({ .app = "Store", .icon = "package", .title = "Installed",
//                .body = "Ladybird is ready." });
#pragma once

#include <instantos/accounts.h>
#include <instantos/settings.h>
#include <syscall.hpp>

namespace ui {

struct Notification {
    const char* app = "";      // the app's name, as the app list shows it
    const char* icon = "";     // a line icon of /System/Assets/icons ("mail")
    const char* title = "";
    const char* body = "";
    const char* status = "";   // a warning chip ("Needs a look"), or ""
    const char* action = "";   // the button's label ("Manage space"), or ""
    const char* run = "";      // the installed app the button opens (its name, "Settings"), or ""
};

namespace notify_detail {
inline void append(char* out, unsigned size, const char* text) {
    unsigned n = 0;
    while (n < size && out[n]) ++n;
    for (; text && *text && n + 1 < size; ++text) out[n++] = *text;
    if (n < size) out[n] = '\0';
}
inline void append_number(char* out, unsigned size, unsigned long long value) {
    char rev[24];
    int k = 0;
    do {
        rev[k++] = static_cast<char>('0' + value % 10);
        value /= 10;
    } while (value && k < 23);
    char digits[24];
    for (int i = 0; i < k; ++i) digits[i] = rev[k - 1 - i];
    digits[k] = '\0';
    append(out, size, digits);
}
}  // namespace notify_detail

// "user.NAME.notify." + rest (the account `user`, else the caller's own).
inline void notify_key(char* out, unsigned size, const char* rest, const char* user = nullptr) {
    out[0] = '\0';
    ac_account me = {};
    const char* name = user;
    if (!name && ac_me(&me) == 0 && me.uid != 0) name = me.name;
    if (name && name[0]) {
        notify_detail::append(out, size, "user.");
        notify_detail::append(out, size, name);
        notify_detail::append(out, size, ".");
    }
    notify_detail::append(out, size, "notify.");
    notify_detail::append(out, size, rest);
}

// Posts it; false when the settings store is not there.
inline bool notify(const Notification& n, const char* user = nullptr) {
    const unsigned long long seconds =
        _syscall_impl(static_cast<std::uint64_t>(std::Syscall::GetUnixTimeNs), 0, 0, 0) / 1000000000ull;
    static unsigned counter = 0;
    const unsigned long long id = seconds * 100 + (counter++ % 100);
    char idText[24] = {};
    notify_detail::append_number(idText, sizeof(idText), id);
    struct Field { const char* name; const char* value; };
    char timeText[24] = {};
    notify_detail::append_number(timeText, sizeof(timeText), seconds);
    const Field fields[] = { { "app", n.app }, { "icon", n.icon }, { "title", n.title }, { "body", n.body },
                             { "status", n.status }, { "action", n.action }, { "run", n.run }, { "time", timeText } };
    for (const Field& f : fields) {
        if (!f.value || !f.value[0]) continue;
        char rest[64] = {};
        notify_detail::append(rest, sizeof(rest), idText);
        notify_detail::append(rest, sizeof(rest), ".");
        notify_detail::append(rest, sizeof(rest), f.name);
        char key[128];
        notify_key(key, sizeof(key), rest, user);
        if (is_set(key, f.value) < 0) return false;
    }
    char key[128];
    // The oldest one falls off the list: its fields go too.
    notify_key(key, sizeof(key), "ids.29", user);
    char oldest[24] = {};
    if (is_get(key, oldest, sizeof(oldest)) > 0 && oldest[0]) {
        char prefix[64] = {};
        notify_detail::append(prefix, sizeof(prefix), oldest);
        notify_detail::append(prefix, sizeof(prefix), ".");
        notify_key(key, sizeof(key), prefix, user);
        is_delete_prefix(key);
    }
    notify_key(key, sizeof(key), "ids", user);
    if (is_push(key, idText, 30) < 0) return false;
    notify_key(key, sizeof(key), "unread", user);
    is_set_int(key, is_get_int(key, 0) + 1);
    return true;
}

}  // namespace ui
