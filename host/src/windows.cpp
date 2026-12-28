// Windows, input and the clipboard on SDL: the compositor's part. All of SDL's
// video calls are made on the main thread, which runs the event loop; the
// program runs on a thread of its own and reaches them through
// SDL_RunOnMainThread. So a window keeps repainting while the system holds
// the main thread (Windows and macOS do during a resize).

#include "host.hpp"

#include <instantos/clipboard.h>

namespace host {

struct Window {
    std::uint32_t id;
    SDL_Window* window;
    SDL_Renderer* renderer;
    SDL_Texture* texture;       // front, on the GPU
    int textureWidth;
    int textureHeight;
    bool shown;                 // on the screen: from the first frame on
    int width;                  // the content's size the program knows, in its pixels
    int height;
    int buttons;

    // With the lock:
    Queue* queue;
    Surface* surface;
    std::uint32_t* front;       // the last frame committed
    int frontWidth;
    int frontHeight;
    SDL_Rect dirty;             // of front, not in texture yet
    Window* next;
};

namespace {

Window* gWindows;               // changed on the main thread, with the lock
std::uint32_t gNextId = 1;
Uint32 gWakeEvent;              // a frame was committed, or quit
SDL_AtomicInt gWakePending;
SDL_AtomicInt gStopping;        // 1: asked to; 2: and the asking thread is out of SDL
int gExitCode;
SDL_AtomicU32 gClipboardSequence;
SDL_AtomicInt gDark;
float gForcedScale;             // $ZANDEX_SCALE, or 0

// ---- events to the program ----------------------------------------------------

std::Event make_event(std::EventType type) {
    std::Event event = {};
    event.type = type;
    return event;
}

void post(Window* window, const std::Event& event) {
    const std::IPCMessage message = std::make_event_message(event);
    SDL_LockMutex(lock);
    Queue* queue = window->queue;
    if (event.type == std::EventType::Pointer && event.pointer.action == std::PointerEventAction::Move &&
        queue->count > 0) {
        // A program that is busy gets the latest position, not each on the way.
        std::IPCMessage& last = queue->messages[(queue->first + queue->count - 1) % Queue::kCapacity];
        std::Event before = {};
        if (std::event_from_message(last, &before) && before.type == std::EventType::Pointer &&
            before.pointer.action == std::PointerEventAction::Move && before.pointer.buttons == event.pointer.buttons) {
            std::Event merged = event;
            merged.pointer.deltaX += before.pointer.deltaX;
            merged.pointer.deltaY += before.pointer.deltaY;
            last = std::make_event_message(merged);
            SDL_UnlockMutex(lock);
            return;
        }
    }
    queue_push(queue, message);
    SDL_UnlockMutex(lock);
}

void post_window(Window* window, std::WindowEventAction action) {
    std::Event event = make_event(std::EventType::Window);
    event.window.action = action;
    event.window.windowId = window->id;
    event.window.width = window->width;
    event.window.height = window->height;
    post(window, event);
}

Window* find(SDL_WindowID id) {
    for (Window* window = gWindows; window; window = window->next) {
        if (SDL_GetWindowID(window->window) == id) {
            return window;
        }
    }
    return nullptr;
}

// ---- sizes ----------------------------------------------------------------------

// How many of the screen's pixels one of the program's is: the display's
// scale. The UI library draws at one size, so the frame is enlarged.
float scale_of(const Window* window) {
    const float scale = gForcedScale > 0 ? gForcedScale : SDL_GetWindowDisplayScale(window->window);
    return scale > 0 ? scale : 1.0f;
}

float density_of(const Window* window) {
    const float density = SDL_GetWindowPixelDensity(window->window);
    return density > 0 ? density : 1.0f;
}

// Tells the program when the window's content has another size.
void update_size(Window* window) {
    int width = 0;
    int height = 0;
    if ((SDL_GetWindowFlags(window->window) & SDL_WINDOW_MINIMIZED) != 0 ||
        !SDL_GetWindowSizeInPixels(window->window, &width, &height) || width <= 0 || height <= 0) {
        return;
    }
    const float scale = scale_of(window);
    width = SDL_max(1, static_cast<int>(SDL_lroundf(static_cast<float>(width) / scale)));
    height = SDL_max(1, static_cast<int>(SDL_lroundf(static_cast<float>(height) / scale)));
    if (width != window->width || height != window->height) {
        window->width = width;
        window->height = height;
        post_window(window, std::WindowEventAction::Resized);
    }
}

// Gives the content width x height of the program's pixels.
void set_size(Window* window, int width, int height) {
    const float units = scale_of(window) / density_of(window);
    int w = static_cast<int>(SDL_lroundf(static_cast<float>(width) * units));
    int h = static_cast<int>(SDL_lroundf(static_cast<float>(height) * units));
    SDL_Rect usable;
    if (SDL_GetDisplayUsableBounds(SDL_GetDisplayForWindow(window->window), &usable)) {
        // On the screen with its title bar, which is not counted here.
        const int title = static_cast<int>(40 * units);
        w = SDL_min(w, usable.w);
        h = SDL_min(h, usable.h - title);
    }
    SDL_SetWindowSize(window->window, SDL_max(w, 1), SDL_max(h, 1));
}

// ---- frames ---------------------------------------------------------------------

void present(Window* window) {
    std::uint32_t corner = 0;
    SDL_LockMutex(lock);
    if (!window->front) {
        SDL_UnlockMutex(lock);
        return;
    }
    const int width = window->frontWidth;
    const int height = window->frontHeight;
    if (!window->texture || window->textureWidth != width || window->textureHeight != height) {
        SDL_DestroyTexture(window->texture);
        // The surface's pixels are B, G, R, A bytes; the alpha means nothing.
        window->texture = SDL_CreateTexture(window->renderer, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING,
                                            width, height);
        window->textureWidth = width;
        window->textureHeight = height;
        window->dirty = { 0, 0, width, height };
        if (!window->texture) {
            window->textureWidth = 0;
            SDL_UnlockMutex(lock);
            log("no texture for the window: %s", SDL_GetError());
            return;
        }
        SDL_SetTextureBlendMode(window->texture, SDL_BLENDMODE_NONE);
    }
    if (window->dirty.w > 0) {
        const SDL_Rect& dirty = window->dirty;
        SDL_UpdateTexture(window->texture, &dirty, window->front + static_cast<std::size_t>(dirty.y) * width + dirty.x,
                          width * 4);
        window->dirty = {};
    }
    corner = window->front[static_cast<std::size_t>(width) * height - 1];
    SDL_UnlockMutex(lock);

    int outWidth = 0;
    int outHeight = 0;
    SDL_GetCurrentRenderOutputSize(window->renderer, &outWidth, &outHeight);
    const float scale = scale_of(window);
    // While a resize is under way the last frame has the old size: it stays
    // as it is, at the top left, on its own background.
    SDL_FRect target = { 0, 0, static_cast<float>(width) * scale, static_cast<float>(height) * scale };
    if (width == window->width && height == window->height) {
        target.w = static_cast<float>(outWidth);
        target.h = static_cast<float>(outHeight);
    }
    const bool whole = SDL_fmodf(scale, 1.0f) == 0.0f;
    SDL_SetTextureScaleMode(window->texture, whole ? SDL_SCALEMODE_NEAREST : SDL_SCALEMODE_LINEAR);
    SDL_SetRenderDrawColor(window->renderer, static_cast<Uint8>(corner >> 16), static_cast<Uint8>(corner >> 8),
                           static_cast<Uint8>(corner), 255);
    SDL_RenderClear(window->renderer);
    SDL_RenderTexture(window->renderer, window->texture, nullptr, &target);
    SDL_RenderPresent(window->renderer);
}

void present_new_frames() {
    for (Window* window = gWindows; window; window = window->next) {
        SDL_LockMutex(lock);
        const bool fresh = window->dirty.w > 0;
        SDL_UnlockMutex(lock);
        if (!fresh) {
            continue;
        }
        present(window);
        if (!window->shown) {
            // Hidden until now, so it never shows empty.
            window->shown = true;
            SDL_ShowWindow(window->window);
            present(window);
        }
    }
}

// ---- keys -----------------------------------------------------------------------

// On Zandex one event carries a key and what it typed. SDL sends the text (by
// the user's layout, dead keys and input methods included) right after the
// key, so a press is held back until the next event shows whether it typed.
struct PendingKey {
    Window* window;     // null: none
    std::Event event;
    bool altGr;
};
PendingKey gKey;

void flush_key() {
    if (gKey.window) {
        post(gKey.window, gKey.event);
        gKey.window = nullptr;
    }
}

std::uint16_t modifiers_of(SDL_Keymod mod) {
    std::uint16_t out = 0;
    if (mod & SDL_KMOD_SHIFT) out |= std::KeyModifierShift;
    if (mod & SDL_KMOD_CTRL) out |= std::KeyModifierControl;
    if (mod & SDL_KMOD_ALT) out |= std::KeyModifierAlt;
    if (mod & SDL_KMOD_CAPS) out |= std::KeyModifierCapsLock;
    if (mod & SDL_KMOD_NUM) out |= std::KeyModifierNumLock;
#ifdef __APPLE__
    // Command does there what Control does here: Cmd+C copies.
    if (mod & SDL_KMOD_GUI) out |= std::KeyModifierControl;
#else
    if (mod & SDL_KMOD_GUI) out |= std::KeyModifierSuper;
#endif
    return out;
}

void encode(std::uint32_t code, char* out) {
    char* end = SDL_UCS4ToUTF8(code, out);
    *end = '\0';
}

void key_event(Window* window, const SDL_KeyboardEvent& key) {
    // SDL's scancodes are the USB HID usages Zandex's key codes are, up to
    // the modifiers; what it numbers above them has no code here.
    if (key.scancode == SDL_SCANCODE_UNKNOWN || key.scancode > SDL_SCANCODE_RGUI) {
        return;
    }
    std::Event event = make_event(std::EventType::Key);
    event.key.action = !key.down ? std::KeyEventAction::Release
                       : key.repeat ? std::KeyEventAction::Repeat
                                    : std::KeyEventAction::Press;
    event.key.keycode = static_cast<std::uint16_t>(key.scancode);
    event.key.modifiers = modifiers_of(key.mod);
    if (!key.down) {
        post(window, event);
        return;
    }
    if ((event.key.modifiers & (std::KeyModifierControl | std::KeyModifierAlt)) != 0) {
        // A shortcut types nothing, but carries its letter ("c" for Ctrl+C).
        const SDL_Keymod plain = key.mod & (SDL_KMOD_SHIFT | SDL_KMOD_CAPS | SDL_KMOD_NUM);
        const SDL_Keycode code = SDL_GetKeyFromScancode(key.scancode, plain, false);
        if (code >= 0x20 && code != 0x7F && (code & (SDLK_SCANCODE_MASK | SDLK_EXTENDED_MASK)) == 0) {
            encode(code, event.key.text);
        }
    }
    gKey = { window, event, (key.mod & (SDL_KMOD_RALT | SDL_KMOD_MODE)) != 0 };
#ifdef __APPLE__
    gKey.altGr = (key.mod & SDL_KMOD_ALT) != 0;     // either Option key types
#endif
}

void text_event(Window* window, const char* text) {
    if (!text || !text[0]) {
        return;
    }
    const char* at = text;
    while (*at) {
        const char* from = at;
        const Uint32 code = SDL_StepUTF8(&at, nullptr);
        if (code < 0x20 || code == 0x7F) {
            continue;
        }
        std::Event event = make_event(std::EventType::Key);
        if (gKey.window == window) {
            // The key held back typed this.
            event = gKey.event;
            gKey.window = nullptr;
            if (gKey.altGr) {
                event.key.modifiers &= static_cast<std::uint16_t>(~(std::KeyModifierControl | std::KeyModifierAlt));
            }
        }
        SDL_memset(event.key.text, 0, sizeof(event.key.text));
        SDL_memcpy(event.key.text, from, static_cast<std::size_t>(at - from));
        post(window, event);
    }
}

// ---- the pointer ------------------------------------------------------------------

std::uint16_t buttons_of(SDL_MouseButtonFlags state) {
    // Left 1, right 2, middle 4 (ui::MouseButton).
    return static_cast<std::uint16_t>(((state & SDL_BUTTON_LMASK) ? 1 : 0) | ((state & SDL_BUTTON_RMASK) ? 2 : 0) |
                                      ((state & SDL_BUTTON_MMASK) ? 4 : 0));
}

std::Event pointer_event(const Window* window, std::PointerEventAction action, float x, float y) {
    const float units = density_of(window) / scale_of(window);
    std::Event event = make_event(std::EventType::Pointer);
    event.pointer.action = action;
    event.pointer.buttons = static_cast<std::uint16_t>(window->buttons);
    event.pointer.x = static_cast<std::int32_t>(SDL_floorf(x * units));
    event.pointer.y = static_cast<std::int32_t>(SDL_floorf(y * units));
    return event;
}

// ---- the loop ---------------------------------------------------------------------

void handle(const SDL_Event& event) {
    if (event.type == SDL_EVENT_TEXT_INPUT) {
        if (Window* window = find(event.text.windowID)) {
            text_event(window, event.text.text);
        }
        return;
    }
    if (event.type == gWakeEvent) {
        return;     // may come between a key and its text
    }
    flush_key();

    switch (event.type) {
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
        if (Window* window = find(event.key.windowID)) {
            key_event(window, event.key);
        }
        break;
    case SDL_EVENT_MOUSE_MOTION:
        if (Window* window = find(event.motion.windowID)) {
            std::Event move = pointer_event(window, std::PointerEventAction::Move, event.motion.x, event.motion.y);
            move.pointer.deltaX = static_cast<std::int32_t>(event.motion.xrel);
            move.pointer.deltaY = static_cast<std::int32_t>(event.motion.yrel);
            post(window, move);
        }
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        if (Window* window = find(event.button.windowID)) {
            const int bit = buttons_of(SDL_BUTTON_MASK(event.button.button));
            const int buttons = event.button.down ? window->buttons | bit : window->buttons & ~bit;
            if (buttons != window->buttons) {
                window->buttons = buttons;
                post(window, pointer_event(window, std::PointerEventAction::Button, event.button.x, event.button.y));
            }
        }
        break;
    case SDL_EVENT_MOUSE_WHEEL:
        if (Window* window = find(event.wheel.windowID); window && event.wheel.integer_y != 0) {
            std::Event scroll =
                pointer_event(window, std::PointerEventAction::Scroll, event.wheel.mouse_x, event.wheel.mouse_y);
            scroll.pointer.deltaY = event.wheel.integer_y;
            post(window, scroll);
        }
        break;
    case SDL_EVENT_WINDOW_MOUSE_LEAVE:
        if (Window* window = find(event.window.windowID); window && window->buttons == 0) {
            // Off the content, so nothing stays highlighted.
            post(window, pointer_event(window, std::PointerEventAction::Move, -1.0f, -1.0f));
        }
        break;
    case SDL_EVENT_WINDOW_FOCUS_GAINED:
    case SDL_EVENT_WINDOW_FOCUS_LOST:
        if (Window* window = find(event.window.windowID)) {
            const bool gained = event.type == SDL_EVENT_WINDOW_FOCUS_GAINED;
            if (gained) {
                SDL_AddAtomicU32(&gClipboardSequence, 1);   // may have changed unseen
            }
            post_window(window, gained ? std::WindowEventAction::FocusGained : std::WindowEventAction::FocusLost);
        }
        break;
    case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
        if (Window* window = find(event.window.windowID)) {
            post_window(window, std::WindowEventAction::CloseRequested);
        }
        break;
    case SDL_EVENT_QUIT:
        for (Window* window = gWindows; window; window = window->next) {
            post_window(window, std::WindowEventAction::CloseRequested);
        }
        break;
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
        if (Window* window = find(event.window.windowID)) {
            present(window);
        }
        break;
    case SDL_EVENT_SYSTEM_THEME_CHANGED:
        SDL_SetAtomicInt(&gDark, SDL_GetSystemTheme() == SDL_SYSTEM_THEME_DARK ? 1 : 0);
        for (Window* window = gWindows; window; window = window->next) {
            post_window(window, std::WindowEventAction::ThemeChanged);
        }
        break;
    case SDL_EVENT_CLIPBOARD_UPDATE:
        SDL_AddAtomicU32(&gClipboardSequence, 1);
        break;
    case SDL_EVENT_RENDER_DEVICE_RESET:
        for (Window* window = gWindows; window; window = window->next) {
            SDL_DestroyTexture(window->texture);
            window->texture = nullptr;
            present(window);
        }
        break;
    default:
        break;
    }
}

// Called as events are made, also while the system keeps the main thread in a
// loop of its own for a resize: sizes and repaints are done here.
bool SDLCALL watch(void*, SDL_Event* event) {
    switch (event->type) {
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
    case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
        if (Window* window = find(event->window.windowID)) {
            // Not drawn here: SDL still has the framebuffer of the old size.
            update_size(window);
        }
        break;
    case SDL_EVENT_WINDOW_EXPOSED:
        if (Window* window = find(event->window.windowID)) {
            present(window);
        }
        break;
    default:
        break;
    }
    return true;
}

// ---- on the main thread, for the program ----------------------------------------

struct Creation {
    int width;
    int height;
    Window* made;
};

void SDLCALL create_on_main(void* raw) {
    Creation& creation = *static_cast<Creation*>(raw);
    Window* window = static_cast<Window*>(SDL_calloc(1, sizeof(Window)));
    Queue* queue = static_cast<Queue*>(SDL_calloc(1, sizeof(Queue)));
    if (!window || !queue) {
        SDL_free(window);
        SDL_free(queue);
        return;
    }
    queue->references = 1;
    window->queue = queue;
    window->id = gNextId++;
    window->width = creation.width;
    window->height = creation.height;
    window->window = SDL_CreateWindow("", creation.width, creation.height,
                                      SDL_WINDOW_HIDDEN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    window->renderer = window->window ? SDL_CreateRenderer(window->window, nullptr) : nullptr;
    if (!window->renderer) {
        log("no window: %s", SDL_GetError());
        SDL_DestroyWindow(window->window);
        SDL_free(queue);
        SDL_free(window);
        return;
    }
    SDL_LockMutex(lock);
    window->next = gWindows;
    gWindows = window;
    SDL_UnlockMutex(lock);
    set_size(window, creation.width, creation.height);
    SDL_SetWindowPosition(window->window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
    const float units = scale_of(window) / density_of(window);
    SDL_SetWindowMinimumSize(window->window, static_cast<int>(240 * units), static_cast<int>(120 * units));
    SDL_StartTextInput(window->window);
    creation.made = window;
}

void SDLCALL destroy_on_main(void* raw) {
    Window* window = static_cast<Window*>(raw);
    if (gKey.window == window) {
        gKey.window = nullptr;
    }
    SDL_LockMutex(lock);
    for (Window** link = &gWindows; *link; link = &(*link)->next) {
        if (*link == window) {
            *link = window->next;
            break;
        }
    }
    queue_release(window->queue);
    surface_release(window->surface);
    SDL_UnlockMutex(lock);
    SDL_DestroyTexture(window->texture);
    SDL_DestroyRenderer(window->renderer);
    SDL_DestroyWindow(window->window);
    SDL_free(window->front);
    SDL_free(window);
}

struct Title {
    Window* window;
    const char* text;
};

void SDLCALL title_on_main(void* raw) {
    const Title& title = *static_cast<Title*>(raw);
    SDL_SetWindowTitle(title.window->window, title.text);
}

struct Control {
    Window* window;
    std::WindowControlAction action;
    int x;
    int y;
    int width;
    int height;
    std::uint64_t status;
};

void SDLCALL control_on_main(void* raw) {
    Control& control = *static_cast<Control*>(raw);
    Window* window = control.window;
    bool ok = true;
    switch (control.action) {
    case std::WindowControlAction::Minimize:
    case std::WindowControlAction::RequestMinimize:
        ok = SDL_MinimizeWindow(window->window);
        break;
    case std::WindowControlAction::Maximize:
    case std::WindowControlAction::RequestMaximize:
        ok = SDL_MaximizeWindow(window->window);
        break;
    case std::WindowControlAction::Restore:
    case std::WindowControlAction::RequestRestore:
        ok = SDL_RestoreWindow(window->window);
        break;
    case std::WindowControlAction::RequestFullscreen:
        ok = SDL_SetWindowFullscreen(window->window, true);
        break;
    case std::WindowControlAction::RequestWindowed:
        ok = SDL_SetWindowFullscreen(window->window, false);
        break;
    case std::WindowControlAction::RequestPointerLock:
        ok = SDL_SetWindowRelativeMouseMode(window->window, true);
        break;
    case std::WindowControlAction::ReleasePointerLock:
        ok = SDL_SetWindowRelativeMouseMode(window->window, false);
        break;
    case std::WindowControlAction::WarpPointer: {
        const float units = scale_of(window) / density_of(window);
        SDL_WarpMouseInWindow(window->window, static_cast<float>(control.x) * units,
                              static_cast<float>(control.y) * units);
        break;
    }
    case std::WindowControlAction::RequestResize:
        if (control.width < 1 || control.height < 1 || control.width > 8192 || control.height > 8192) {
            control.status = error(kInvalid);
            return;
        }
        set_size(window, control.width, control.height);
        break;
    case std::WindowControlAction::Close:
        post_window(window, std::WindowEventAction::CloseRequested);
        break;
    default:
        control.status = error(kNoSyscall);
        return;
    }
    control.status = ok ? 0 : error(kIo);
}

// ---- the clipboard ----------------------------------------------------------------

bool is_text(const char* mime) {
    return SDL_strncmp(mime, "text/plain", 10) == 0 || SDL_strcmp(mime, "UTF8_STRING") == 0 ||
           SDL_strcmp(mime, "TEXT") == 0 || SDL_strcmp(mime, "STRING") == 0;
}

// What was copied, kept until something else is.
struct Copied {
    int count;
    char mimes[IC_MAX_FORMATS][48];
    char* data[IC_MAX_FORMATS];
    std::size_t sizes[IC_MAX_FORMATS];
};

void SDLCALL free_copied(void* raw) {
    Copied* copied = static_cast<Copied*>(raw);
    for (int i = 0; copied && i < copied->count; ++i) {
        SDL_free(copied->data[i]);
    }
    SDL_free(copied);
}

const void* SDLCALL copied_data(void* raw, const char* mime, std::size_t* size) {
    const Copied* copied = static_cast<const Copied*>(raw);
    *size = 0;
    for (int i = 0; mime && i < copied->count; ++i) {
        if (SDL_strcmp(copied->mimes[i], mime) == 0 || (is_text(copied->mimes[i]) && is_text(mime))) {
            *size = copied->sizes[i];
            return copied->data[i];
        }
    }
    return nullptr;
}

struct ClipboardCall {
    std::uint64_t op;
    std::uint64_t a;
    std::uint64_t b;
    std::uint64_t c;
    std::uint64_t d;
    std::uint64_t status;
};

std::uint64_t copy(const ic_format* formats, std::uint64_t count) {
    if (!formats || count == 0 || count > IC_MAX_FORMATS) {
        return error(kInvalid);
    }
    Copied* copied = static_cast<Copied*>(SDL_calloc(1, sizeof(Copied)));
    if (!copied) {
        return error(kNoMemory);
    }
    const char* mimes[IC_MAX_FORMATS + 4];
    std::size_t offered = 0;
    for (std::uint64_t i = 0; i < count; ++i) {
        const ic_format& format = formats[i];
        char* data = format.size <= IC_MAX_ENTRY_BYTES ? static_cast<char*>(SDL_malloc(format.size + 1)) : nullptr;
        if (!format.mime || !data) {
            SDL_free(data);
            free_copied(copied);
            return error(format.mime ? kNoMemory : kInvalid);
        }
        SDL_memcpy(data, format.data, format.size);
        data[format.size] = '\0';
        SDL_strlcpy(copied->mimes[copied->count], format.mime, sizeof(copied->mimes[0]));
        copied->data[copied->count] = data;
        copied->sizes[copied->count] = format.size;
        mimes[offered++] = copied->mimes[copied->count++];
        if (is_text(format.mime) && offered + 4 <= SDL_arraysize(mimes)) {
            // The names other programs ask for text by.
            mimes[offered++] = "text/plain;charset=utf-8";
            mimes[offered++] = "UTF8_STRING";
            mimes[offered++] = "STRING";
        }
    }
    // SDL calls free_copied when this is replaced, but not when it fails.
    if (!SDL_SetClipboardData(copied_data, free_copied, copied, mimes, offered)) {
        log("nothing was copied: %s", SDL_GetError());
        return error(kIo);
    }
    return SDL_AddAtomicU32(&gClipboardSequence, 1) + 1;
}

std::uint64_t paste(const char* mime, char* buffer, std::uint64_t capacity) {
    std::size_t size = 0;
    void* data = nullptr;
    if (!mime || !mime[0] || is_text(mime)) {
        if (!SDL_HasClipboardText()) {
            return error(kNoEntry);
        }
        char* text = SDL_GetClipboardText();
        size = text ? SDL_strlen(text) : 0;
        data = text;
    } else {
        data = SDL_GetClipboardData(mime, &size);
    }
    if (!data) {
        return error(kNoEntry);
    }
    if (buffer) {
        SDL_memcpy(buffer, data, size < capacity ? size : capacity);
    }
    SDL_free(data);
    return size;
}

void SDLCALL clipboard_on_main(void* raw) {
    ClipboardCall& call = *static_cast<ClipboardCall*>(raw);
    if (call.op == IC__SET) {
        call.status = copy(reinterpret_cast<const ic_format*>(call.a), call.b);
    } else {
        // Only the clipboard itself (entry 0): its history is the system's.
        call.status = call.a != 0 ? error(kNoEntry)
                                  : paste(reinterpret_cast<const char*>(call.b), reinterpret_cast<char*>(call.c), call.d);
    }
}

}  // namespace

// ---- the kernel's side --------------------------------------------------------------

Window* window_create(int width, int height) {
    Creation creation = { width, height, nullptr };
    SDL_RunOnMainThread(create_on_main, &creation, true);
    return creation.made;
}

void window_destroy(Window* window) {
    SDL_RunOnMainThread(destroy_on_main, window, true);
}

Queue* window_queue(Window* window) {
    return window->queue;
}

bool window_post(std::uint64_t id, const std::Event& event) {
    bool found = false;
    SDL_LockMutex(lock);
    for (Window* window = gWindows; window; window = window->next) {
        if (window->id == id) {
            found = queue_push(window->queue, std::make_event_message(event));
        }
    }
    SDL_UnlockMutex(lock);
    return found;
}

void window_title(Window* window, const char* title) {
    Title call = { window, title ? title : "" };
    SDL_RunOnMainThread(title_on_main, &call, true);
}

void window_attach(Window* window, Surface* surface) {
    ++surface->references;
    surface_release(window->surface);
    window->surface = surface;
}

// The frame is copied: the program goes on painting while it is shown.
bool surface_committed(Surface* surface, int x, int y, int width, int height) {
    bool visible = false;
    for (Window* window = gWindows; window; window = window->next) {
        if (window->surface != surface) {
            continue;
        }
        SDL_Rect dirty = { x, y, width, height };
        const SDL_Rect all = { 0, 0, surface->width, surface->height };
        if (!window->front || window->frontWidth != surface->width || window->frontHeight != surface->height) {
            std::uint32_t* front = static_cast<std::uint32_t*>(
                SDL_malloc(static_cast<std::size_t>(surface->width) * surface->height * sizeof(std::uint32_t)));
            if (!front) {
                continue;
            }
            SDL_free(window->front);
            window->front = front;
            window->frontWidth = surface->width;
            window->frontHeight = surface->height;
            window->dirty = {};
            dirty = all;
        }
        if (!SDL_GetRectIntersection(&dirty, &all, &dirty)) {
            continue;
        }
        for (int row = dirty.y; row < dirty.y + dirty.h; ++row) {
            const std::size_t at = static_cast<std::size_t>(row) * surface->width + dirty.x;
            SDL_memcpy(window->front + at, surface->pixels + at, static_cast<std::size_t>(dirty.w) * 4);
        }
        if (window->dirty.w > 0) {
            SDL_GetRectUnion(&window->dirty, &dirty, &window->dirty);
        } else {
            window->dirty = dirty;
        }
        visible = true;
    }
    return visible;
}

void frames_ready() {
    if (SDL_SetAtomicInt(&gWakePending, 1) == 0) {
        SDL_Event event = {};
        event.type = gWakeEvent;
        SDL_PushEvent(&event);
    }
}

std::uint64_t window_control(Window* window, std::WindowControlAction action, std::uint64_t xy, int width, int height) {
    Control control = { window, action, static_cast<std::int32_t>(xy & 0xFFFFFFFFull), static_cast<std::int32_t>(xy >> 32),
                        width, height, 0 };
    SDL_RunOnMainThread(control_on_main, &control, true);
    return control.status;
}

std::uint64_t clipboard(std::uint64_t op, std::uint64_t a, std::uint64_t b, std::uint64_t c, std::uint64_t d) {
    if (op == IC__SEQUENCE) {
        return SDL_GetAtomicU32(&gClipboardSequence);
    }
    if (op != IC__SET && op != IC__GET) {
        return error(kNoSyscall);
    }
    ClipboardCall call = { op, a, b, c, d, error(kIo) };
    SDL_RunOnMainThread(clipboard_on_main, &call, true);
    return call.status;
}

bool system_prefers_dark() {
    return SDL_GetAtomicInt(&gDark) != 0;
}

void windows_start() {
    gWakeEvent = SDL_RegisterEvents(1);
    SDL_SetAtomicU32(&gClipboardSequence, 1);
    SDL_SetAtomicInt(&gDark, SDL_GetSystemTheme() == SDL_SYSTEM_THEME_DARK ? 1 : 0);
    if (const char* scale = SDL_getenv("ZANDEX_SCALE")) {
        const float value = static_cast<float>(SDL_atof(scale));
        gForcedScale = value >= 0.5f && value <= 8.0f ? value : 0.0f;
    }
    SDL_AddEventWatch(watch, nullptr);
}

int windows_run() {
    while (SDL_GetAtomicInt(&gStopping) == 0) {
        SDL_Event event;
        if (SDL_WaitEvent(&event)) {
            do {
                handle(event);
            } while (SDL_PollEvent(&event));
        }
        flush_key();
        SDL_SetAtomicInt(&gWakePending, 0);
        present_new_frames();
    }
    while (SDL_GetAtomicInt(&gStopping) != 2) {
        SDL_Delay(1);
    }
    return gExitCode;
}

void windows_stop(int code) {
    gExitCode = code;
    SDL_SetAtomicInt(&gStopping, 1);
    SDL_Event event = {};
    event.type = gWakeEvent;
    SDL_PushEvent(&event);
    SDL_SetAtomicInt(&gStopping, 2);
}

}  // namespace host
