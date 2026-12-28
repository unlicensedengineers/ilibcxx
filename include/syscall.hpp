#pragma once

#include <cstddef.hpp>
#include <cstdint.hpp>

extern "C" std::uint64_t _syscall_impl(
    std::uint64_t number,
    std::uint64_t arg1 = 0,
    std::uint64_t arg2 = 0,
    std::uint64_t arg3 = 0,
    std::uint64_t arg4 = 0,
    std::uint64_t arg5 = 0
);

// The program's environment (libinstant's, or mlibc's in the mlibc builds).
extern "C" char** environ;

namespace std {
struct OSInfo {
    char osname[10];
    char loggedOnUser[32];
    char cpuname[64];
    char maxRamGB[8];
    char usedRamGB[8];
    uint8_t major;
    uint8_t minor;
    uint8_t patch;
    uint64_t buildnum;
};

// One CPU, as reported by the CpuInfo syscall.
struct CpuInfoEntry {
    uint32_t index;         // SMP index (0 = boot CPU)
    uint32_t lapicId;
    uint64_t deviceIrqs;    // device interrupts this CPU served
    uint32_t currentPid;    // 0 while idle
    uint32_t reserved;
};

// Interface configuration, read with NetGetConfig and set with NetSetConfig.
// Addresses are IPv4 in network byte order, as in sockaddr_in.
constexpr std::uint32_t NET_CONFIG_MAX_DNS = 3;
constexpr std::uint32_t NET_CONFIG_DOMAIN_SIZE = 64;

enum NetConfigFlags : std::uint32_t {
    NetConfigUp = 1u << 0,      // an address is configured
    NetConfigDhcp = 1u << 1,    // ... and it came from a DHCP lease
};

// NetSetConfig modes.
enum NetConfigMode : std::uint64_t {
    NetConfigStatic = 0,        // use address/netmask/gateway/dns from the struct
    NetConfigDhcpStart = 1,     // drop the address and ask DHCP from scratch
    NetConfigDhcpRenew = 2,     // renew the current lease now
    NetConfigDown = 3,          // no address, DHCP off
};

struct NetConfig {
    std::uint32_t flags;           // NetConfigFlags
    std::uint32_t address;
    std::uint32_t netmask;
    std::uint32_t gateway;
    std::uint32_t dns[NET_CONFIG_MAX_DNS];
    std::uint32_t dnsCount;
    std::uint32_t dhcpServer;      // 0 unless from DHCP
    std::uint32_t leaseSeconds;    // granted lease, 0xFFFFFFFF = infinite
    std::uint32_t leaseRemaining;  // seconds left on it
    std::uint32_t ntpServer;       // NTP server (DHCP option 42), 0 if none
    std::uint64_t generation;      // changes whenever the configuration does
    char domain[NET_CONFIG_DOMAIN_SIZE];   // DHCP domain name, "" if none
    std::uint32_t linkUp;          // 1 while the NIC has a link
    char device[16];               // driver of the NIC in use ("e1000", "rtl8168h", ...), "" if none
};

// A NIC's driver and link, read with NetLinkInfo (from the driver's answers to
// Linux's SIOCETHTOOL where it gives them, else what every NIC can say).
struct NetLinkInfo {
    char ifname[16];       // "eth0", "wlan0"
    char driver[32];       // "e1000", "virtio-net" ...
    char version[32];      // the driver's version, "" if it gives none
    char firmware[32];     // the NIC's firmware, "" if none
    char bus[32];          // "0000:00:03.0", "" if unknown
    uint32_t linkUp;       // 1 with a link
    uint32_t speedMbps;    // 0 when unknown (no link, or the driver does not say)
    uint8_t duplex;        // 0 half, 1 full, 0xff unknown
    uint8_t autoneg;       // 1 when the speed was negotiated
    uint8_t port;          // Linux's PORT_*: 0 twisted pair, 3 fibre ..., 0xff unknown
    uint8_t reserved;
    uint8_t mac[6];
    uint8_t reserved2[2];
};

struct ProcInfoEntry {
    uint32_t pid;
    uint32_t parentPID;
    uint32_t uid;
    uint32_t gid;
    uint32_t sessionID;
    uint32_t state;
    uint32_t priority;
    uint32_t flags;
    int32_t exitCode;
    char name[64];
};

enum StorageInfoFlags : uint32_t {
    StorageInfoPresent = 1 << 0,
    StorageInfoReadable = 1 << 1,
    StorageInfoWritable = 1 << 2,
    StorageInfoMounted = 1 << 3,
    StorageInfoFormatted = 1 << 4,
};

struct StorageInfo {
    uint64_t totalSize;
    uint32_t sectorSize;
    uint32_t flags;
    int32_t mountError;
    uint32_t reserved;
    char deviceName[32];
    char fsType[16];
    char mountPath[64];
};

struct SigActionInfo {
    std::uint64_t handler;
    std::uint64_t mask;
    std::uint64_t flags;
    std::uint64_t restorer;
};

struct SignalStackInfo {
    std::uint64_t sp;
    std::uint64_t size;
    std::uint32_t flags;
    std::uint32_t reserved;
};

struct LoginInfo {
    char username[32];
    char password[64];
};

struct SessionInfo {
    uint32_t sessionID;
    uint32_t uid;
    uint32_t gid;
    uint32_t leaderPID;
    uint64_t loginTime;
    uint8_t state;
};

struct Stat {
    uint64_t st_dev;
    uint64_t st_ino;
    uint32_t st_mode;
    uint32_t st_nlink;
    uint32_t st_uid;
    uint32_t st_gid;
    uint64_t st_rdev;
    uint64_t st_size;
    uint64_t st_blksize;
    uint64_t st_blocks;
    uint64_t st_atime;
    uint64_t st_mtime;
    uint64_t st_ctime;
};

struct PollFD {
    std::int64_t fd;
    std::int16_t events;
    std::int16_t revents;
};

struct UserInfo {
    uint32_t uid;
    uint32_t gid;
    char username[32];
    char homeDir[256];
    char shell[256];
};

// PTY / TTY support (matches the kernel's KernelWinsize / KernelTermios and
// the ioctl request numbers in include/cpu/tty/pty.hpp).
struct Winsize {
    std::uint16_t ws_row;
    std::uint16_t ws_col;
    std::uint16_t ws_xpixel;
    std::uint16_t ws_ypixel;
};

struct KTermios {
    std::uint32_t c_iflag;
    std::uint32_t c_oflag;
    std::uint32_t c_cflag;
    std::uint32_t c_lflag;
    std::uint8_t c_line;
    std::uint8_t c_cc[32];
    std::uint32_t c_ibaud;
    std::uint32_t c_obaud;
};

inline constexpr std::uint64_t TIOCSCTTY = 0x540E;
inline constexpr std::uint64_t TIOCGPGRP = 0x540F;
inline constexpr std::uint64_t TIOCSPGRP = 0x5410;
inline constexpr std::uint64_t TIOCGWINSZ = 0x5413;
inline constexpr std::uint64_t TIOCSWINSZ = 0x5414;
inline constexpr std::uint64_t TIOCGPTN = 0x80045430;
inline constexpr std::uint64_t TCGETS = 0x5401;
inline constexpr std::uint64_t TCSETS = 0x5402;

struct SurfaceInfo {
    std::uint64_t id;
    std::uint32_t width;
    std::uint32_t height;
    std::uint32_t format;
    std::uint32_t pitch;
    std::uint32_t dirtyX;
    std::uint32_t dirtyY;
    std::uint32_t dirtyWidth;
    std::uint32_t dirtyHeight;
    std::uint64_t address;
};

enum WindowStateFlags : std::uint32_t {
    WindowStateNone = 0,
    WindowStateFocused = 1 << 0,
    WindowStateMinimized = 1 << 1,
    WindowStateMaximized = 1 << 2,
    WindowStateClosed = 1 << 3,
    // The window covers the whole screen without a frame (the compositor put
    // it there for a RequestFullscreen of its owner's), and the taskbar hides
    // while it is on top.
    WindowStateFullscreen = 1 << 4,
    // Its owner asked for fullscreen (RequestFullscreen) and has not left it.
    WindowStateWantsFullscreen = 1 << 5,
    // Its owner asked for the pointer (RequestPointerLock): while the window
    // has the focus the compositor hides the pointer and sends it every
    // pointer event (deltaX/deltaY are the motion; x, y stay put).
    WindowStateWantsPointerLock = 1 << 6,
    // Its owner asked for it maximized (RequestMaximize); the compositor
    // maximizes it into the work area, which clears this.
    WindowStateWantsMaximize = 1 << 7
};

// CompositorCreateWindow's flags.
enum WindowCreateFlags : uint32_t {
    // A popup (a menu, a drop-down list, a tooltip): no frame, no taskbar
    // tile, never focused (the keys stay with its owner's focused window),
    // always over the ordinary windows. It starts hidden; its owner places it
    // in screen coordinates (its x, y are its content's) and shows and hides
    // it (PopupPlace, PopupShow, PopupHide).
    WindowFlagPopup = 1 << 0
};

enum class WindowControlAction : std::uint32_t {
    Restore = 0,
    Minimize = 1,
    Maximize = 2,
    Close = 3,
    // Compositor only, the window id unused: keys stop going to the focused
    // window (the compositor still gets them) until released or it exits.
    GrabKeyboard = 4,
    ReleaseKeyboard = 5,
    // The window's owner may ask for these two on its own windows: they set or
    // clear WindowStateWantsFullscreen, and the compositor acts on it.
    RequestFullscreen = 6,
    RequestWindowed = 7,
    // Compositor only: the window's content at (x, y), width x height (the
    // screen), and back to where it was.
    Fullscreen = 8,
    ExitFullscreen = 9,
    // The owner, on a popup of its own: its content at (x, y) of the screen
    // (maxXY = x | y << 32), maxWidth x maxHeight; shown over everything;
    // hidden. No window events follow.
    PopupPlace = 10,
    PopupShow = 11,
    PopupHide = 12,
    // The owner, on any window of its own: as Minimize.
    RequestMinimize = 13,
    // The owner, on a window of its own: set or clear
    // WindowStateWantsPointerLock (relative mouse for games).
    RequestPointerLock = 14,
    ReleasePointerLock = 15,
    // The owner (or the compositor), on a focused window: the pointer to
    // (x, y) of its content (maxXY = x | y << 32); a Move event follows.
    WarpPointer = 16,
    // The owner, on an ordinary window of its own that is neither maximized
    // nor fullscreen: its content becomes maxWidth x maxHeight (1 to 8192);
    // a Resized event follows. Programs whose windows size themselves (Qt).
    RequestResize = 17,
    // The owner, on an ordinary window of its own: maximized (sets
    // WindowStateWantsMaximize; the compositor knows the work area), and back
    // from maximized (as Restore). Electron and Chromium's windows.
    RequestMaximize = 18,
    RequestRestore = 19
};

struct WindowInfo {
    std::uint64_t id;
    std::uint32_t ownerPID;
    std::uint32_t flags;
    std::uint32_t state;
    std::int32_t x;
    std::int32_t y;
    std::int32_t width;
    std::int32_t height;
    std::uint64_t surfaceID;
    std::uint32_t zOrder;
    char title[64];
};

struct IPCMessage {
    uint64_t id;
    uint32_t senderPID;
    uint16_t flags;
    uint16_t reserved;
    uint64_t size;
    uint8_t data[256];
};

inline constexpr uint16_t IPC_MESSAGE_REQUEST = 1 << 0;
inline constexpr uint16_t IPC_MESSAGE_EVENT = 1 << 1;

enum class EventType : uint16_t {
    None = 0,
    Key,
    Pointer,
    Window
};

enum class KeyEventAction : uint16_t {
    Press = 0,
    Release,
    Repeat
};

enum KeyModifiers : uint16_t {
    KeyModifierNone = 0,
    KeyModifierShift = 1 << 0,
    KeyModifierControl = 1 << 1,
    KeyModifierAlt = 1 << 2,
    KeyModifierCapsLock = 1 << 3,
    KeyModifierSuper = 1 << 4,
    KeyModifierNumLock = 1 << 5
};

// Key codes: the USB HID keyboard usage (page 0x07) of the physical key,
// whichever keyboard it came from (PS/2 scancodes are translated). They name
// keys, not characters: KeyEvent.text carries what the key typed.
enum KeyCode : std::uint16_t {
    KeyNone = 0x00,
    KeyA = 0x04, KeyB, KeyC, KeyD, KeyE, KeyF, KeyG, KeyH, KeyI, KeyJ, KeyK, KeyL, KeyM,
    KeyN, KeyO, KeyP, KeyQ, KeyR, KeyS, KeyT, KeyU, KeyV, KeyW, KeyX, KeyY, KeyZ,
    Key1 = 0x1E, Key2, Key3, Key4, Key5, Key6, Key7, Key8, Key9, Key0,
    KeyEnter = 0x28, KeyEscape, KeyBackspace, KeyTab, KeySpace,
    KeyMinus = 0x2D, KeyEqual, KeyLeftBracket, KeyRightBracket, KeyBackslash,
    KeySemicolon = 0x33, KeyApostrophe, KeyGrave, KeyComma, KeyPeriod, KeySlash,
    KeyCapsLock = 0x39,
    KeyF1 = 0x3A, KeyF2, KeyF3, KeyF4, KeyF5, KeyF6, KeyF7, KeyF8, KeyF9, KeyF10, KeyF11, KeyF12,
    KeyPrintScreen = 0x46, KeyScrollLock, KeyPause, KeyInsert, KeyHome, KeyPageUp,
    KeyDelete, KeyEnd, KeyPageDown, KeyRight, KeyLeft, KeyDown, KeyUp,
    KeyNumLock = 0x53, KeypadSlash, KeypadAsterisk, KeypadMinus, KeypadPlus, KeypadEnter,
    Keypad1 = 0x59, Keypad2, Keypad3, Keypad4, Keypad5, Keypad6, Keypad7, Keypad8, Keypad9, Keypad0,
    KeypadPeriod = 0x63, KeyNonUsBackslash, KeyApplication,
    // The HID keyboard page's volume keys; consumer-page keys (0x0C: 0xE2, 0xE9,
    // 0xEA) and PS/2's E0 20/30/2E are reported as these.
    KeyMute = 0x7F, KeyVolumeUp, KeyVolumeDown,
    KeyLeftControl = 0xE0, KeyLeftShift, KeyLeftAlt, KeyLeftSuper,
    KeyRightControl, KeyRightShift, KeyRightAlt, KeyRightSuper,
};

enum class PointerEventAction : uint16_t {
    Move = 0,
    Button,
    Scroll
};

enum class WindowEventAction : uint16_t {
    None = 0,
    FocusGained,
    FocusLost,
    CloseRequested,
    Resized,
    Moved,
    // The compositor: the theme (light/dark) changed; reread it and repaint.
    ThemeChanged
};

// action: Press, Release, or Repeat while held. keycode: a KeyCode.
// modifiers: KeyModifiers held or locked at the time. text: the UTF-8 the key
// typed, NUL-terminated, "" for keys that type nothing printable (Enter,
// Backspace, Tab and Escape included: tell those by keycode). With Control
// held, text is still the plain character ("c" for Ctrl+C).
struct KeyEvent {
    KeyEventAction action;
    uint16_t modifiers;
    uint16_t keycode;
    uint16_t reserved;
    char text[8];
};

struct PointerEvent {
    PointerEventAction action;
    uint16_t buttons;
    int32_t x;
    int32_t y;
    int32_t deltaX;
    int32_t deltaY;
};

struct WindowEvent {
    WindowEventAction action;
    uint16_t reserved0;
    uint32_t windowId;
    int32_t x;
    int32_t y;
    int32_t width;
    int32_t height;
};

struct Event {
    EventType type;
    uint16_t reserved0;
    uint32_t reserved1;
    union {
        KeyEvent key;
        PointerEvent pointer;
        WindowEvent window;
        uint8_t raw[48];
    };
};

struct GPUCapsetInfo {
    std::uint32_t index;
    std::uint32_t capsetId;
    std::uint32_t capsetMaxVersion;
    std::uint32_t capsetMaxSize;
};

struct GPUCapsetData {
    std::uint32_t capsetId;
    std::uint32_t capsetVersion;
    std::uint32_t bufferSize;
    std::uint32_t actualSize;
    std::uint64_t buffer;
};

struct GPUContextCreate {
    std::uint32_t ctxId;
    std::uint32_t capsetId;
    std::uint32_t contextInit;
    std::uint8_t ringIdx;
    std::uint8_t useRingIdx;
    std::uint8_t reserved[2];
    char debugName[64];
};

struct GPUResourceCreate3D {
    std::uint32_t ctxId;
    std::uint32_t resourceId;
    std::uint32_t target;
    std::uint32_t format;
    std::uint32_t bind;
    std::uint32_t width;
    std::uint32_t height;
    std::uint32_t depth;
    std::uint32_t arraySize;
    std::uint32_t lastLevel;
    std::uint32_t nrSamples;
    std::uint32_t flags;
};

struct GPUResourceDestroy {
    std::uint32_t ctxId;
    std::uint32_t resourceId;
    std::uint8_t hasBacking;
    std::uint8_t reserved[3];
};

struct GPUResourceUUID {
    std::uint32_t resourceId;
    std::uint8_t uuid[16];
};

struct GPUSubmit3D {
    std::uint32_t ctxId;
    std::uint32_t size;
    std::uint64_t commands;
    std::uint8_t transportOk;
    std::uint8_t responseOk;
    std::uint8_t reserved[6];
    std::uint32_t responseType;
    std::uint64_t submittedFence;
    std::uint64_t completedFence;
};

struct GPUWaitFence {
    std::uint64_t fenceId;
    std::uint64_t timeoutIterations;
    std::uint64_t completedFence;
    std::uint32_t responseType;
    std::uint8_t completed;
    std::uint8_t reserved[3];
};

struct GPUVenusProbe {
    std::uint8_t available;
    std::uint8_t replyOk;
    std::uint8_t reserved[2];
    std::uint32_t capsetVersion;
    std::uint32_t wireFormatVersion;
    std::uint32_t vkXmlVersion;
    std::uint32_t instanceVersion;
    std::uint32_t responseType;
};

struct GPUVenusVulkan {
    std::uint8_t ringOk;
    std::uint8_t instanceOk;
    std::uint8_t physDevOk;
    std::uint8_t propsOk;
    std::uint8_t deviceOk;
    std::uint8_t computeOk;
    std::uint8_t reserved[2];
    std::uint32_t physDevCount;
    std::uint32_t apiVersion;
    std::uint32_t driverVersion;
    std::uint32_t vendorId;
    std::uint32_t deviceId;
    std::uint32_t deviceType;
    std::uint32_t computeElements;
    std::uint32_t computeMismatches;
    std::uint64_t instanceHandle;
    std::uint64_t deviceHandle;
    char deviceName[256];
};

enum class FileType : int {
    Regular,
    Directory,
    CharDevice,
    BlockDevice,
    Symlink,
    Pipe,
    Socket
};

struct DirEntry {
    char name[256];
    uint64_t inode;
    FileType type;
};

using Handle = uint64_t;
using FileHandle = Handle;
using ThreadHandle = Handle;
using ThreadStartRoutine = void (*)(void*);

enum class HandleType : uint16_t {
    None = 0,
    File,
    Process,
    Thread,
    Window,
    Surface,
    EventQueue,
    Service,
    Timer,
    SharedMemory,
    GpuContext,
    Font,
    Pipe,
    Socket,
    Audio,
    Vmo,
    Port,
    Event,
    Channel,
    Job,
    Directory
};

inline constexpr std::uint64_t HANDLE_TYPE_SHIFT = 48;
inline constexpr std::uint64_t HANDLE_SLOT_MASK = 0xFFFFFFFFULL;

constexpr Handle make_handle(HandleType type, std::uint64_t slot) noexcept {
    return (static_cast<std::uint64_t>(type) << HANDLE_TYPE_SHIFT) | (slot & HANDLE_SLOT_MASK);
}

inline constexpr FileHandle STDIN_HANDLE = 0;
inline constexpr FileHandle STDOUT_HANDLE = 1;
inline constexpr FileHandle STDERR_HANDLE = 2;

struct FBInfo {
    uint64_t addr;
    uint32_t width;
    uint32_t height;
    uint32_t pitch;
    uint32_t pixelFormat;
    uint64_t fbSize;
    uint32_t redMask;
    uint32_t greenMask;
    uint32_t blueMask;
};

inline constexpr int NSIG = 32;
inline constexpr int SIGKILL = 9;
inline constexpr int SIGSEGV = 11;
inline constexpr int SIGTERM = 15;

using sighandler_t = void (*)(int);

enum class Syscall : uint64_t {
    OSInfo,
    ProcInfo,
    Exit,
    Write,
    Read,
    Open,
    Close,
    GetPID,
    Fork,
    Exec,
    Wait,
    Kill,
    Mmap,
    Munmap,
    Yield,
    Sleep,
    GetTime,
    Clear,
    FBInfo,
    FBMap,
    Signal,
    SigReturn,
    Login,
    Logout,
    GetUID,
    GetGID,
    SetUID,
    SetGID,
    GetSessionID,
    GetSessionInfo,
    Chdir,
    Getcwd,
    Mkdir,
    Rmdir,
    Unlink,
    Stat,
    Dup,
    Dup2,
    Pipe,
    Getppid,
    Spawn,
    GetUserInfo,
    Readdir,
    FBFlush,
    SharedAlloc,
    SharedMap,
    SharedFree,
    SurfaceCreate,
    SurfaceMap,
    SurfaceCommit,
    SurfacePoll,
    CompositorCreateWindow,
    WindowEventQueue,
    WindowSetTitle,
    WindowAttachSurface,
    WindowList,
    WindowFocus,
    WindowMove,
    WindowResize,
    WindowControl,
    QueueCreate,
    QueueSend,
    QueueReceive,
    QueueReply,
    QueueRequest,
    ServiceRegister,
    ServiceConnect,
    NetGetMAC,
    NetSend,
    NetRecv,
    NetLinkStatus,
    NetPing,
    NetProcessPackets,
    NetGetPingReply,
    ThreadCreate,
    ThreadExit,
    ThreadJoin,
    Seek,
    GPUCapsetInfo,
    GPUCapset,
    GPUContextCreate,
    GPUContextDestroy,
    GPUResourceCreate3D,
    GPUResourceDestroy,
    GPUResourceAssignUUID,
    GPUSubmit3D,
    GPUWaitFence,
    GetUnixTime,
    SerialWrite,
    Fcntl,
    Mprotect,
    Poll,
    Truncate,
    Rename,
    Chmod,
    Utime,
    Fstat,
    Link,
    Symlink,
    Readlink,
    Lstat,
    Sigprocmask,
    Socket,
    Bind,
    Connect,
    Listen,
    Accept,
    Send,
    Recv,
    Shutdown,
    GetSockOpt,
    SetSockOpt,
    StorageInfo,
    StorageFormat,
    StorageMount,
    Sigaction,
    Sigaltstack,
    ThreadSignal,
    SetThreadPointer,
    Ioctl,
    Access,
    Statfs,
    Chown,
    Mknod,
    GetEntropy,
    GetSockName,
    GetPeerName,
    GPUVenusProbeCall,
    GPUVenusVulkanCall,
    Pipe2,
    Fsync,
    MmapFile,
    Msync,
    FdPath,
    FdTableStash,
    FdTableFetch,
    ThreadClone,
    SchedSetAffinity,
    SchedGetAffinity,
    GetCpu,
    CpuInfo,
    NetGetConfig,
    NetSetConfig,
    SendTo,
    RecvFrom,
    GetTimeNs,
    SetItimer,
    GetItimer,
    GetUnixTimeNs,
    SetUnixTime,
    WindowPostEvent,
    KernelLog,
    GpuTest,
    Reboot,
    Display,
    SocketPair,
    SocketSendMsg,
    SocketRecvMsg,
    SurfaceFromBuffer,   // (dma-buf handle, width << 32 | height, pitch << 32 | format) -> surface handle
    SurfaceWaitIdle,     // (surface, timeout ms): 0 once no window shows it and the compositor let it go
    SurfaceExportBuffer, // (surface id; compositor): a GPU-buffer surface's dma-buf as a File handle, or -errno
    StorageSync,         // (mode: 0 all, 1 only due) commit the ext4 volumes' running transactions
    MemBench,            // (root; spec, size, reps) time one kernel memcpy/memset variant
    ModuleList,          // (ModuleInfo* buffer, capacity) the loaded driver modules; returns how many
    ModuleLoad,          // (root; path) load an .idrv driver module
    PartitionList,       // (PartitionRecord* buffer, capacity) every disk's GPT partitions; returns how many
    PartitionSetType,    // (root; disk, index) give an InstantOS partition the InstantOS data type
    PartitionMount,      // (root; disk, index, path) mount an InstantOS partition's ext4
    FutexWait,           // (u32* address, expected, timeout ns or ~0) sleep until woken; 0 or -errno
    FutexWake,           // (u32* address, count) wake up to count waiters; returns how many
    GetTgid,             // the process's id (GetPID is the calling thread's)
    ThreadExitNotify,    // (u32* word) ThreadExit(0) that then stores 0 in word and wakes its waiters
    MemfdCreate,         // (name, flags) a file of shared memory without a name; a File handle
    Sigsuspend,          // (maskPtr) waits with that mask until a handler has run; -EINTR
    Sigpending,          // (setPtr) the pending signals that are blocked
    Sigtimedwait,        // (setPtr, siginfoPtr, timeoutNs; ~0 = none) takes a pending one of the set
    Tgkill,              // (tgid, tid, sig) to one thread (si_code SI_TKILL); tgid 0 = any
    GetRlimit,           // (resource, {cur, max}*) RLIMIT_NOFILE is kept; others unlimited
    SetRlimit,           // (resource, const {cur, max}*) RLIMIT_NOFILE checked and kept
    Madvise,             // (addr, length, advice) MADV_DONTNEED/MADV_FREE drop private pages
    Profile,             // (op, arg1, arg2) root: the kernel's sampling profiler (/bin/kprof)
    AudioTest,           // 181: (AudioTestCommand, a, b, c, d) root: play PCM on the audio device (/bin/audio-test)
    Audio,               // 182: (AudioCommand, a, b, c) audio devices: info, open a stream (root), wait, volume
    SharedGrant,         // 183: (handle, pid) give a process a handle to the same shared memory; its handle value
    SysStats,            // 184: (op, a, b, c) the Task Manager's figures: SysStatsInfo, ProcStatsEntry records
    Clipboard,           // 185: (op, a, b, c, d) the system's clipboard and its history: ClipboardOp
    Accounts,            // 186: (op, a, b, c) who can sign in: AccountsOp
    EfiVariable,         // 187: (EfiVariableOp, EfiVariableRequest*) UEFI variables: the boot menu (set: root)
    PartitionInfo,       // 188: (disk, index, PartitionDetails*) a partition's file system, label and mount
    SleepNs,               // 189: (ns) sleep at least this long, to the tick (nanosleep)
    Epoll,                 // 190: (op, a, b, c, d) Linux's epoll: 0 create(flags), 1 ctl(ep, op, handle, event*), 2 wait(ep, events*, max, ms)
    EventFd,               // 191: (initial, flags) Linux's eventfd: a counter read and written as 8 bytes
    WindowShare,           // 192: (op, arg) 0: the id of the caller's window handle arg; 1: a drawing handle to window id arg (its owner process or a descendant)
    Vmo,                   // 193: (op, a, b, c, d) virtual memory objects (VmoOp; plans/objects.md)
    Handle,                // 194: (op, a, b, c) handles themselves (HandleOp): duplicate with fewer rights, replace, send, info
    PRead,                 // 195: (handle, buffer, count, offset) read at offset; the handle's own offset stays (pread)
    PWrite,                // 196: (handle, buffer, count, offset) write at offset; the handle's own offset stays (pwrite)
    NetLinkInfo,           // 197: (name, NetLinkInfo*) a NIC's driver, speed and duplex; name null or "" for the one in use
    PosixTimer,            // 198: (op, a, b, c, d) POSIX timers (timer_create ...)
};

// Vmo (193): memory as an object held by handle (<instantos/vmo.h>). A new
// VMO's handle has every right; Read/Write/Map/Execute/Resize/Duplicate/
// Transfer limit what a handle may do, and a mapping's protection is limited
// by its handle's rights, also later (mprotect answers EACCES). Errors are
// -errno: EBADF (not a VMO), EACCES (a right missing), EPERM (a memfd's seal),
// EINVAL, ENOMEM.
enum class VmoOp : std::uint64_t {
    Create = 0,    // (size, flags 0) -> handle
    Read = 1,      // (handle, buffer, count, offset) -> bytes read (short at the end)
    Write = 2,     // (handle, buffer, count, offset) -> bytes written (grows it)
    GetSize = 3,   // (handle) -> size
    SetSize = 4,   // (handle, size): Write and Resize; a mapping past the end reads zeros
    Map = 5,       // (handle, VmoMapArgs*) -> address; unmap with Munmap
    FromFd = 6,    // (fd) -> a memfd's or RamFS file's pages, or a regular file's (read-only)
    Info = 7,      // (handle, VmoInfo*)
    SetName = 8,   // (handle, name, length): Write
    CreateChild = 9,   // (handle, VmoChildArgs*) -> handle: Read and Duplicate
    OpRange = 10,      // (handle, VmoRangeOp, offset, length): Write
};

// A child (step 2). A snapshot (kVmoChildSnapshot) is copy-on-write: it reads
// as the parent until a page of its own is made, by a write or a mapping
// touching it (what the parent writes later may or may not show: Zircon's
// "snapshot at least on write"); its handle gets Write and Resize. A slice
// (kVmoChildSlice) is a window onto the same memory that cannot change size
// and must lie inside the parent. Offsets page-aligned, sizes rounded up.
constexpr std::uint64_t kVmoChildSnapshot = 1;
constexpr std::uint64_t kVmoChildSlice = 2;
// A strict snapshot: the parent's contents at this moment exactly (step 4).
constexpr std::uint64_t kVmoChildSnapshotStrict = 4;
// VmoInfo::flags: a file's pages (VmoOp::FromFd of a regular file, step 3).
constexpr std::uint32_t kVmoInfoFile = 4;
struct VmoChildArgs {
    std::uint64_t flags;
    std::uint64_t offset;
    std::uint64_t size;
};
// Commit makes the pages now; Decommit gives them back (they read as zeros;
// not on a snapshot); Zero zeroes them.
enum class VmoRangeOp : std::uint64_t {
    Commit = 1,
    Decommit = 2,
    Zero = 3,
};

// Protection is MemoryProtRead/Write/Execute (at least one) or MemoryProtNone;
// 0 is refused. Without kVmoMapFixed, addr is ignored.
constexpr std::uint64_t kVmoMapFixed = 1;
struct VmoMapArgs {
    std::uint64_t addr;
    std::uint64_t offset;   // page-aligned, into the VMO
    std::uint64_t length;   // rounded up to pages
    std::uint64_t prot;
    std::uint64_t flags;
};

struct VmoInfo {
    std::uint64_t id;          // the object's id, as HandleInfo's
    std::uint64_t size;
    std::uint64_t committed;   // bytes of memory it holds now
    std::uint32_t rights;      // the handle's
    std::uint32_t flags;       // kVmoChildSnapshot, kVmoChildSlice: what kind of child it is
    char name[32];
    std::uint64_t mappings;
};

// Handle (194). Only VMO handles may be duplicated, replaced or sent for now;
// Info answers for any handle.
enum class HandleOp : std::uint64_t {
    Duplicate = 0,   // (handle, rights) -> a new handle with those rights (a subset; kHandleSameRights)
    Replace = 1,     // (handle, rights) -> a new handle, the old one closed
    Send = 2,        // (handle, pid, flags kHandleSendMove) -> its value in process pid (needs Transfer)
    Info = 3,        // (handle, HandleInfo*)
};
constexpr std::uint64_t kHandleSameRights = 0xFFFFFFFFULL;
constexpr std::uint64_t kHandleSendMove = 1;
struct HandleInfo {
    std::uint32_t type;     // HandleType
    std::uint32_t rights;
    std::uint64_t id;       // the object's id, 0 for objects without one yet
};

// WindowShare (192): another process draws into a window. Op 1 gives the
// owner's process or one it started (Chromium's GPU process) a handle that
// can attach and commit surfaces to window `arg` (by the id op 0 told the
// owner); it never keeps the window open: the window goes when its owner's
// handles do, and the drawing handle then fails. -ENOENT, -EPERM.
enum class WindowShareOp : std::uint64_t {
    Id = 0,
    OpenForDrawing = 1,
};

// Clipboard (185): the system's clipboard and its history (cpu/clipboard.hpp,
// <instantos/clipboard.h>). An entry is up to kClipboardMaxFormats
// representations of one thing (a MIME type and its bytes: "text/plain"
// UTF-8, "image/png"); the newest is the clipboard, the rest its history
// (Super+V). Any program may read and write it.
constexpr std::uint32_t kClipboardMaxFormats = 4;
constexpr std::uint32_t kClipboardMaxHistory = 25;
constexpr std::uint64_t kClipboardMaxEntryBytes = 64ULL << 20;

enum ClipboardOp : std::uint64_t {
    ClipboardSet = 0,       // (const ClipboardFormatIn*, count) a new entry on top; its id (a text already there moves up)
    ClipboardGet = 1,       // (id (0: the top), mime (0/"": its first), buffer, capacity) the size; copies up to capacity
    ClipboardList = 2,      // (ClipboardEntryInfo*, capacity) the entries, newest first; how many there are
    ClipboardSelect = 3,    // (id) that entry goes on top
    ClipboardRemove = 4,    // (id) forgets it; 0: every entry
    ClipboardSequence = 5,  // () a number that changes whenever the clipboard does
};

struct ClipboardFormatIn {
    std::uint64_t mime;   // a NUL-terminated MIME type, at most 47 characters
    std::uint64_t data;
    std::uint64_t size;
};

struct ClipboardEntryInfo {
    std::uint64_t id;
    std::uint64_t timeNs;                     // Unix time it was copied
    std::uint32_t sourcePID;
    std::uint32_t formatCount;
    char source[32];                     // the copying program's name
    char mimes[kClipboardMaxFormats][48];
    std::uint64_t sizes[kClipboardMaxFormats];
    char preview[160];                   // the start of its "text/plain" (whole characters), or ""
};

// Accounts (186): who can sign in (cpu/user/user.hpp, <instantos/accounts.h>).
// (op, a, b, c). List: (AccountInfo* out, capacity) the count. Add: (const
// AccountRequest*) an administrator's: the new uid. Remove: (uid) an
// administrator's, not yourself, not root, not the last administrator.
// SetPassword: (const AccountRequest*: uid, password, oldPassword) your own
// with the old one, anyone's as an administrator; "" is none.
// SetDisplayName: (const AccountRequest*: uid, displayName). SetFlags: (uid,
// flags, mask) AccountAdmin and AccountHidden an administrator's,
// AccountAutoLogin your own too. Verify: (const AccountRequest*: name,
// password) root only: 0 or -EACCES. Status: (AccountsStatus*).
enum AccountFlags : uint32_t {
    AccountAdmin = 1u << 0,
    AccountAutoLogin = 1u << 1,
    AccountHidden = 1u << 2,
    AccountNoPassword = 1u << 3,
};

enum AccountsOp : uint64_t {
    AccountsList = 0,
    AccountsAdd = 1,
    AccountsRemove = 2,
    AccountsSetPassword = 3,
    AccountsSetDisplayName = 4,
    AccountsSetFlags = 5,
    AccountsVerify = 6,
    AccountsStatusOp = 7,
    // (const AccountRequest*: name, password): with that account's password
    // the calling process becomes it (uid and gid): su. -EACCES otherwise.
    AccountsBecome = 8,
};

struct AccountInfo {
    uint32_t uid;
    uint32_t gid;
    uint32_t flags;                      // AccountFlags
    uint32_t reserved;
    uint64_t createdUnix;
    uint64_t passwordChangedUnix;
    char name[32];
    char displayName[64];
    char home[128];
};

struct AccountRequest {
    uint32_t uid;
    uint32_t flags;
    char name[32];
    char displayName[64];
    char password[128];
    char oldPassword[128];
};

enum AccountsStatusFlags : uint32_t {
    AccountsPersistent = 1u << 0,        // kept in /config/users.db
    AccountsNeedsSetup = 1u << 1,        // installed, no account but root yet
    AccountsLive = 1u << 2,              // the live image
};

struct AccountsStatus {
    uint32_t flags;                      // AccountsStatusFlags
    uint32_t count;
    char forcedAutoLogin[32];            // the tests' (QEMU fw_cfg opt/instantos/autologin), or ""
};


// SysStats (184): what the Task Manager shows. Op 0 (SysStatsSystem): the
// system, into a SysStatsInfo; op 1 (SysStatsProcesses): (entries, capacity,
// total*) one ProcStatsEntry per process, its threads folded in. CPU times
// are nanoseconds since boot; a rate is the difference of two readings.
constexpr uint32_t kSysStatsMaxCpus = 16;

enum SysStatsOp : uint64_t {
    SysStatsSystem = 0,
    SysStatsProcesses = 1,
    SysStatsCpuTime = 2,   // (tid, which): a CPU-time clock in ns; see the kernel header
};

struct SysStatsInfo {
    uint64_t uptimeNs;
    uint32_t cpuCount;
    uint32_t tscKhz;                     // the TSC's rate (about the CPU's base clock)
    uint64_t cpuBusyNs[kSysStatsMaxCpus];
    uint64_t cpuIdleNs[kSysStatsMaxCpus];
    uint64_t memTotalBytes;              // usable RAM
    uint64_t memFreeBytes;
    uint64_t memCachedBytes;             // file pages kept in memory (FileCache)
    uint64_t kernelHeapBytes;
    uint64_t netRxBytes;
    uint64_t netTxBytes;
    uint64_t netRxPackets;
    uint64_t netTxPackets;
    uint64_t diskReadBytes;
    uint64_t diskWriteBytes;
    uint64_t diskReads;
    uint64_t diskWrites;
    uint32_t processCount;
    uint32_t threadCount;
    char cpuName[48];                    // CPUID's brand string
};

struct ProcStatsEntry {
    uint32_t pid;                        // the process (its main thread's id)
    uint32_t parentPID;
    uint32_t uid;
    uint32_t state;                      // the main thread's ProcessState
    uint32_t threads;
    uint32_t priority;
    uint64_t cpuNs;                      // all its threads, since it started
    uint64_t residentBytes;              // user pages present in its address space
    char name[64];
};

// PartitionList's records: the GPT partitions of every disk (DiskRegistry).
struct PartitionRecord {
    std::uint32_t disk;          // the disk's number (AHCI port order), from 0
    std::uint32_t index;         // the GPT entry, from 1 (/dev/disk<disk>p<index>)
    std::uint64_t startByte;
    std::uint64_t lengthByte;
    std::uint8_t typeGuid[16];   // as GPT stores them
    std::uint8_t uniqueGuid[16];
    char name[40];          // the GPT name, ASCII
    std::uint32_t flags;         // PartitionFlags
    std::uint32_t reserved;
};

enum PartitionFlags : std::uint32_t {
    PartitionInstantOS = 1u << 0,   // InstantOS's: /dev node, re-type and mount allowed
    PartitionEsp = 1u << 1,         // the EFI system partition
    PartitionMounted = 1u << 2,     // the root, or mounted by PartitionMount
    PartitionReadOnlyMount = 1u << 3,   // mounted read-only under /XTDrives
};

// PartitionSetType's flags (third argument).
enum PartitionSetTypeFlags : uint64_t {
    PartitionClaim = 1,   // also another system's partition: the installer erases it next
};

// PartitionInfo (188): what a partition holds. fsType: "ext4", "fat32",
// "ntfs", "bitlocker", "luks", "btrfs", "swap", "unknown".
struct PartitionDetails {
    char fsType[24];
    char label[64];        // the volume's label, when it is mounted
    char mountPath[96];    // where it is mounted, "" nowhere
    uint32_t flags;        // PartitionDetailFlags
    uint32_t reserved;
};

enum PartitionDetailFlags : uint32_t {
    PartitionDetailReadOnly = 1u << 0,   // mounted read-only (under /XTDrives)
};

// EfiVariable (187): the firmware's variables (boot/efi_runtime.hpp). Status
// returns 1 when the runtime services are there. Get: size is the buffer's
// capacity in and the variable's size out (-ERANGE when it does not fit).
// Set (root): size 0 deletes. NextName: name in (empty to start) and out with
// its guid; -ENOENT after the last. Data up to 64 KiB.
enum EfiVariableOp : uint64_t {
    EfiVarStatus = 0,
    EfiVarGet = 1,
    EfiVarSet = 2,
    EfiVarNextName = 3,
};

struct EfiVariableRequest {
    uint16_t name[128];    // UTF-16, ends with 0
    uint8_t guid[16];      // as EFI_GUID lays it out
    uint32_t attributes;
    uint32_t reserved;
    uint64_t data;         // the bytes (a user pointer)
    uint64_t size;
};


// ModuleList's records (one per loaded .idrv driver module, docs/idrv.md).
struct ModuleInfo {
    char name[32];
    char version[16];
    char description[80];
    char source[96];        // the file it was loaded from
    std::uint64_t base;          // where its image runs
    std::uint32_t imageSize;
    std::uint32_t devices;       // PCI devices it took
    std::uint32_t relocations;
    std::uint32_t flags;         // ModuleInfoFlags
};

enum ModuleInfoFlags : std::uint32_t {
    ModuleInitFailed = 1u << 0,   // init returned an error (it stays loaded)
    ModuleAtBoot = 1u << 1,       // loaded by the boot scan, not ModuleLoad
};


// StorageSync's argument (mirrors the kernel's StorageSyncMode).
enum class StorageSyncMode : std::uint64_t {
    All = 0,
    Due = 1,
};

// Reboot's argument (mirrors the kernel's RebootMode).
enum class RebootMode : std::uint64_t {
    Restart = 0,
    PowerOff = 1,
};

// GpuTest commands (mirrors the kernel's GpuTestCommand): hardware experiments
// on the Intel Gen9 GPU, for /bin/gpu-test (root only).
enum class GpuTestCommand : std::uint64_t {
    Info = 0,       // map the GGTT and report it (firmware ranges, free space)
    Gtt = 1,        // buffer objects: bind, CPU access both ways, unbind
    FlipOn = 2,     // show a test pattern from a buffer object on plane A
    FlipOff = 3,    // back to the firmware's framebuffer
    Engine = 4,     // the blitter runs commands that store values to memory
    Hang = 5,       // a blitter hang is detected, reset, and the engine works again
    Render = 6,     // the render engine runs commands that store values to memory
    Irq = 7,        // both engines raise MI_USER_INTERRUPT; the caller sleeps until the MSI
    Ppgtt = 8,      // a 48-bit per-process address space: a batch in it stores, read back unflushed
    DrmWithoutGpu = 9, // let /dev/dri/renderD128 open with no Intel GPU (QEMU checks; execbuffer: ENODEV)
    DrmState = 10,     // the request queue, the engines and what the requests took (gpu-test state)
    ClockAuto = 11,    // the GPU clock follows the work (the default)
    ClockMax = 12,     // held at its maximum
    ClockMin = 13,     // held at its minimum
};

// AudioTest commands (mirrors the kernel's AudioTestCommand), root only: the
// first audio device with a fixed stream of 48000 Hz, 2 channels, s16le,
// 8 periods of 1920 bytes (10 ms each).
enum class AudioTestCommand : std::uint64_t {
    Info = 0,   // a = AudioTestResult*: the device and the stream Play would use; counters 0
    Play = 1,   // a = PCM (interleaved s16le stereo), b = bytes (a multiple of 4), c = AudioTestResult*
};

// AudioTest's result (mirrors the kernel's; 96 bytes, no padding).
struct AudioTestResult {
    std::uint64_t framesPlayed;   // frames of the caller's PCM the device read
    std::uint64_t interrupts;     // the device's period interrupts at stop
    std::uint64_t underruns;      // times the hardware passed what was written
    std::uint64_t elapsedUs;      // start .. stop
    std::uint32_t rate;
    std::uint32_t channels;
    std::uint32_t bits;
    std::uint32_t periodBytes;
    std::uint32_t periods;
    std::uint32_t ringBytes;
    char device[32];              // the driver's name, NUL-terminated
    std::uint64_t wakes;          // period interrupts that woke the writer
};
static_assert(sizeof(AudioTestResult) == 96, "AudioTestResult is shared with the kernel");

// Audio commands (mirrors the kernel's AudioCommand; audio plan step 4). A device's
// stream has one owner at a time, normally audio-manager: Open maps the
// device's ring (48000 Hz, 2 channels, s16le interleaved) into the caller and
// gives an Audio handle; the stream ends when the handle and the mapping are
// both gone. The owner writes ahead of the hardware and tells the kernel how
// far (`written`, unwrapped bytes since Start); the kernel follows the
// hardware's position at every period interrupt, and when it passes what was
// written (an underrun) counts it, logs it and silences the ring, so stale
// audio is not looped. The writer then picks up past `played`.
enum class AudioCommand : std::uint64_t {
    Info = 0,       // a = device index, b = AudioDeviceInfo*; -ENODEV past the last device
    Open = 1,       // root: a = device index, b = AudioOpenArgs* (in/out); -EBUSY when owned
    Start = 2,      // a = handle, b = bytes already written into the ring
    Stop = 3,       // a = handle
    Wait = 4,       // a = handle, b = AudioWaitArgs* (in/out)
    SetVolume = 5,  // a = handle, b = step (0 .. volumeSteps-1), c = mute (0/1)
};

struct AudioDeviceInfo {
    char name[32];                // the driver's, NUL-terminated
    std::uint32_t rate;                // the device's preferred format (48000, 2, 16 for HDA)
    std::uint32_t channels;
    std::uint32_t bits;
    std::uint32_t busy;                // a stream owner has it
    std::uint32_t volumeSteps;         // 0: no hardware volume
    std::int32_t volumeStepCentiDb;    // each step, in 1/100 dB
    std::uint32_t volumeZeroDbStep;    // the step at 0 dB
    std::uint32_t hasMute;
    std::uint32_t volumeStep;          // the current setting
    std::uint32_t muted;
    std::uint32_t jacks;               // AudioJack* bits: what is plugged in
    std::uint32_t present;             // 0: unplugged (its slot stays, so indices are stable)
    char label[64];               // for people: "Speakers (Realtek ALC221)"
    std::uint32_t index;               // the slot asked for
    std::uint32_t reserved;
};
static_assert(sizeof(AudioDeviceInfo) == 152, "AudioDeviceInfo is shared with the kernel");

enum AudioJackBits : std::uint32_t {
    AudioJackHeadphone = 1u << 0,
    AudioJackLineOut = 1u << 1,
};

struct AudioOpenArgs {
    std::uint32_t periodBytes;         // in: a multiple of 128 (0: 10 ms)
    std::uint32_t periods;             // in: 2..32 (0: 8)
    std::uint32_t rate;                // in/out: 0 for the device's preferred (Info's rate)
    std::uint32_t channels;            // in/out: 0 for its preferred; s16le interleaved
    std::uint64_t handle;              // out: the Audio handle
    std::uint64_t ring;                // out: where the ring is mapped, read+write
    std::uint32_t ringBytes;           // out: periodBytes * periods
    std::uint32_t reserved;
};
static_assert(sizeof(AudioOpenArgs) == 40, "AudioOpenArgs is shared with the kernel");

struct AudioWaitArgs {
    // In.
    std::uint64_t written;             // stream bytes written into the ring since Start
    std::uint64_t timeoutMs;           // 0: do not block
    std::uint64_t jackEvents;          // the count last seen: a different one returns at once
    // Out. Wait returns after a period interrupt since the handle's last Wait,
    // a jack change, the timeout, or a signal (-EINTR); these are filled in
    // each time.
    std::uint64_t played;              // stream bytes the hardware has read since Start
    std::uint64_t periods;             // period interrupts since Start
    std::uint64_t underruns;           // since Start
    std::uint64_t jackEventsNow;       // jack changes since boot
    std::uint32_t jacks;               // AudioJack* bits
    std::uint32_t running;
};
static_assert(sizeof(AudioWaitArgs) == 64, "AudioWaitArgs is shared with the kernel");

// Display commands (mirrors the kernel's DisplayCommand) (the graphics-compositor only): tear-free presentation on
// the Intel Gen9 display. The kernel owns two scanout buffers the size of the
// screen, mapped write-combining into the caller; the compositor draws into
// the one not shown, then flips to it (the display takes it at the next
// vertical blank).
enum class DisplayCommand : std::uint64_t {
    Acquire = 0,    // arg: DisplayBuffersInfo*; maps the buffers, fills it in (flags = kDisplayEmulated on
                    // the way in also accepts the emulation)
    Flip = 1,       // arg: buffer index; arms the flip and returns at once
    Wait = 2,       // arg: timeout in ms; sleeps until the last flip is on screen (-ETIMEDOUT)
    Release = 3,    // the firmware's framebuffer goes back on screen
    ExportBuffer = 4,   // arg: buffer index; the buffer as an uncached dma-buf (a File handle) to render into on the
                        // GPU (step 8b); -ENODEV with the emulation
    Modes = 5,      // arg: DisplayModesInfo*; the screen's size now and the largest one (anyone may ask)
    SetMode = 6,    // arg: width | height << 32; any size from kDisplayMinWidth x kDisplayMinHeight to the largest,
                    // scaled up to the monitor's mode. Before FbMap and Acquire (-EBUSY after Acquire); -ENODEV
                    // where the size cannot change
};

constexpr std::uint64_t kDisplayMaxBuffers = 2;

struct DisplayBuffersInfo {
    std::uint64_t address[kDisplayMaxBuffers];   // where each buffer is mapped in the caller
    std::uint32_t count;
    std::uint32_t width;
    std::uint32_t height;
    std::uint32_t pitch;                          // bytes per row (XRGB8888)
    std::uint32_t flags;                          // kDisplayEmulated
    std::uint32_t reserved;
};

// Without the Intel display (QEMU) the kernel emulates the buffers: a flip
// copies the buffer to the framebuffer. Only for testing the compositor.
constexpr std::uint32_t kDisplayEmulated = 1;

struct DisplayModesInfo {
    std::uint32_t width;       // now
    std::uint32_t height;
    std::uint32_t maxWidth;    // the largest; 0 when the size cannot change
    std::uint32_t maxHeight;
};
constexpr std::uint32_t kDisplayMinWidth = 1024;
constexpr std::uint32_t kDisplayMinHeight = 576;

enum MemoryProtection : std::uint64_t {
    MemoryProtRead = 1ULL << 0,
    MemoryProtWrite = 1ULL << 1,
    MemoryProtExecute = 1ULL << 2,
};

inline constexpr bool syscall_failed(std::uint64_t result) noexcept {
    return result >= static_cast<std::uint64_t>(-4095);
}

inline constexpr std::uint64_t syscall_legacy_result(std::uint64_t result) noexcept {
    return syscall_failed(result) ? static_cast<std::uint64_t>(-1) : result;
}

ThreadHandle thread_create(ThreadStartRoutine start, void* arg = nullptr, std::uint64_t stackSize = 0) noexcept;
[[noreturn]] void thread_exit(std::uint64_t code = 0) noexcept;
std::uint64_t thread_join(ThreadHandle handle, int* status = nullptr) noexcept;

inline std::uint64_t osinfo(OSInfo* info) noexcept {
    return _syscall_impl(
        static_cast<std::uint64_t>(Syscall::OSInfo),
        reinterpret_cast<std::uint64_t>(info)
    );
}

[[noreturn]] inline void exit(std::uint64_t code) noexcept {
    _syscall_impl(static_cast<std::uint64_t>(Syscall::Exit), code);
    for (;;) {
        asm volatile("");
    }
}

inline std::uint64_t write(FileHandle fileHandle, const void* buffer, std::uint64_t count) noexcept {
    return syscall_legacy_result(_syscall_impl(
        static_cast<std::uint64_t>(Syscall::Write),
        fileHandle,
        reinterpret_cast<std::uint64_t>(buffer),
        count
    ));
}

inline std::uint64_t serial_write(const void* buffer, std::uint64_t count) noexcept {
    return _syscall_impl(
        static_cast<std::uint64_t>(Syscall::SerialWrite),
        reinterpret_cast<std::uint64_t>(buffer),
        count
    );
}

inline std::uint64_t read(FileHandle fileHandle, void* buffer, std::uint64_t count) noexcept {
    return syscall_legacy_result(_syscall_impl(
        static_cast<std::uint64_t>(Syscall::Read),
        fileHandle,
        reinterpret_cast<std::uint64_t>(buffer),
        count
    ));
}

inline FileHandle open(
    const char* path,
    std::uint64_t flags = 0,
    std::uint64_t mode = 0
) noexcept {
    return syscall_legacy_result(_syscall_impl(
        static_cast<std::uint64_t>(Syscall::Open),
        reinterpret_cast<std::uint64_t>(path),
        flags,
        mode
    ));
}

inline std::uint64_t close(Handle handle) noexcept {
    return syscall_legacy_result(_syscall_impl(static_cast<std::uint64_t>(Syscall::Close), handle));
}

inline std::uint64_t ioctl(FileHandle handle, std::uint64_t request, std::uint64_t arg = 0) noexcept {
    return syscall_legacy_result(_syscall_impl(
        static_cast<std::uint64_t>(Syscall::Ioctl),
        handle,
        request,
        arg
    ));
}

inline std::uint64_t seek(FileHandle handle, std::int64_t offset, std::uint64_t whence) noexcept {
    return syscall_legacy_result(_syscall_impl(
        static_cast<std::uint64_t>(Syscall::Seek),
        handle,
        static_cast<std::uint64_t>(offset),
        whence
    ));
}

inline std::uint64_t fcntl(Handle handle, std::uint64_t command, std::uint64_t value = 0) noexcept {
    return syscall_legacy_result(_syscall_impl(
        static_cast<std::uint64_t>(Syscall::Fcntl),
        handle,
        command,
        value
    ));
}

// The calling thread's id; the main thread's is the process's (getpid).
inline std::uint64_t gettid() noexcept {
    return _syscall_impl(static_cast<std::uint64_t>(Syscall::GetPID));
}

inline std::uint64_t getpid() noexcept {
    return _syscall_impl(static_cast<std::uint64_t>(Syscall::GetTgid));
}

// Futexes: sleep until woken, if the word still holds `expected` (0, or -errno),
// and wake up to `count` waiters (how many).
inline constexpr std::uint64_t futex_no_timeout = ~0ULL;
inline std::int64_t futex_wait(const volatile int* word, int expected, std::uint64_t timeout_ns = futex_no_timeout) noexcept {
    return static_cast<std::int64_t>(_syscall_impl(
        static_cast<std::uint64_t>(Syscall::FutexWait),
        reinterpret_cast<std::uint64_t>(word),
        static_cast<std::uint32_t>(expected),
        timeout_ns
    ));
}
inline std::int64_t futex_wake(const volatile int* word, std::uint64_t count) noexcept {
    return static_cast<std::int64_t>(_syscall_impl(
        static_cast<std::uint64_t>(Syscall::FutexWake),
        reinterpret_cast<std::uint64_t>(word),
        count
    ));
}

inline std::uint64_t fork() noexcept {
    return syscall_legacy_result(_syscall_impl(static_cast<std::uint64_t>(Syscall::Fork)));
}

inline std::uint64_t exec(
    const char* path,
    const char* const* argv = nullptr,
    const char* const* envp = nullptr
) noexcept {
    return syscall_legacy_result(_syscall_impl(
        static_cast<std::uint64_t>(Syscall::Exec),
        reinterpret_cast<std::uint64_t>(path),
        reinterpret_cast<std::uint64_t>(argv),
        reinterpret_cast<std::uint64_t>(envp)
    ));
}

inline std::uint64_t wait(std::uint64_t pid, int* status = nullptr, std::uint64_t options = 0) noexcept {
    return syscall_legacy_result(_syscall_impl(
        static_cast<std::uint64_t>(Syscall::Wait),
        pid,
        reinterpret_cast<std::uint64_t>(status),
        options
    ));
}

inline std::uint64_t kill(std::uint64_t pid, std::uint64_t sig) noexcept {
    return syscall_legacy_result(_syscall_impl(static_cast<std::uint64_t>(Syscall::Kill), pid, sig));
}

inline void* mmap(void* address, std::uint64_t length, std::uint64_t protection = 0) noexcept {
    return reinterpret_cast<void*>(syscall_legacy_result(_syscall_impl(
        static_cast<std::uint64_t>(Syscall::Mmap),
        reinterpret_cast<std::uint64_t>(address),
        length,
        protection
    )));
}

inline std::uint64_t mprotect(void* address, std::uint64_t length, std::uint64_t protection) noexcept {
    return syscall_legacy_result(_syscall_impl(
        static_cast<std::uint64_t>(Syscall::Mprotect),
        reinterpret_cast<std::uint64_t>(address),
        length,
        protection
    ));
}

inline std::uint64_t munmap(void* address, std::uint64_t length) noexcept {
    return syscall_legacy_result(_syscall_impl(
        static_cast<std::uint64_t>(Syscall::Munmap),
        reinterpret_cast<std::uint64_t>(address),
        length
    ));
}

inline std::uint64_t yield() noexcept {
    return _syscall_impl(static_cast<std::uint64_t>(Syscall::Yield));
}

inline std::uint64_t sleep(std::uint64_t ms) noexcept {
    return _syscall_impl(static_cast<std::uint64_t>(Syscall::Sleep), ms);
}

inline std::uint64_t gettime() noexcept {
    return _syscall_impl(static_cast<std::uint64_t>(Syscall::GetTime));
}

// The newest `length` bytes (at most 128 KiB) of the kernel log, oldest first.
// Returns the bytes copied, or -errno.
inline std::uint64_t kernel_log(char* buffer, std::uint64_t length) noexcept {
    return _syscall_impl(static_cast<std::uint64_t>(Syscall::KernelLog), reinterpret_cast<std::uint64_t>(buffer), length);
}

// Runs a GPU experiment (root only). `buffer` receives what the kernel logged
// while it ran, ending in a "[gpu-test] <command>: ok" or "...: FAILED" line;
// returns the bytes copied, or -errno (-EPERM, -ENODEV without a Gen9 GPU).
// Restarts or powers off the machine after flushing the disks (root only).
// Returns only on failure: -EPERM, -EINVAL.
inline std::uint64_t reboot(RebootMode mode) noexcept {
    return _syscall_impl(static_cast<std::uint64_t>(Syscall::Reboot), static_cast<std::uint64_t>(mode));
}

// Tear-free presentation for the compositor (see DisplayCommand); -errno on
// failure (-ENODEV without an Intel Gen9 display, -EPERM for anyone else).
inline std::uint64_t display(DisplayCommand command, std::uint64_t arg) noexcept {
    return _syscall_impl(static_cast<std::uint64_t>(Syscall::Display), static_cast<std::uint64_t>(command), arg);
}

inline std::uint64_t gpu_test(GpuTestCommand command, char* buffer, std::uint64_t length) noexcept {
    return _syscall_impl(static_cast<std::uint64_t>(Syscall::GpuTest), static_cast<std::uint64_t>(command),
                         reinterpret_cast<std::uint64_t>(buffer), length);
}

// Audio experiments (root only, see AudioTestCommand): Info fills `result`;
// Play plays `bytes` of `pcm` and fills `result` (also after -EINTR). Returns
// 0 or -errno (-EPERM, -ENODEV, -EBUSY, -EINVAL, -EFAULT, -EINTR, -ETIMEDOUT).
inline std::uint64_t audio_test(AudioTestCommand command, const void* pcm, std::uint64_t bytes,
                                AudioTestResult* result) noexcept {
    if (command == AudioTestCommand::Info) {
        return _syscall_impl(static_cast<std::uint64_t>(Syscall::AudioTest), static_cast<std::uint64_t>(command),
                             reinterpret_cast<std::uint64_t>(result));
    }
    return _syscall_impl(static_cast<std::uint64_t>(Syscall::AudioTest), static_cast<std::uint64_t>(command),
                         reinterpret_cast<std::uint64_t>(pcm), bytes, reinterpret_cast<std::uint64_t>(result));
}

// Audio devices (see AudioCommand): audio(command, a, b, c).
inline std::uint64_t audio(AudioCommand command, std::uint64_t a = 0, std::uint64_t b = 0, std::uint64_t c = 0) noexcept {
    return _syscall_impl(static_cast<std::uint64_t>(Syscall::Audio), static_cast<std::uint64_t>(command), a, b, c);
}

inline std::uint64_t getunixtime() noexcept {
    return _syscall_impl(static_cast<std::uint64_t>(Syscall::GetUnixTime));
}

inline std::uint64_t clear() noexcept {
    return _syscall_impl(static_cast<std::uint64_t>(Syscall::Clear));
}

inline std::uint64_t fb_info(FBInfo* info) noexcept {
    return _syscall_impl(
        static_cast<std::uint64_t>(Syscall::FBInfo),
        reinterpret_cast<std::uint64_t>(info)
    );
}

inline void* fb_map() noexcept {
    return reinterpret_cast<void*>(_syscall_impl(static_cast<std::uint64_t>(Syscall::FBMap)));
}

inline std::uint64_t fb_flush(
    std::uint64_t x,
    std::uint64_t y,
    std::uint64_t w,
    std::uint64_t h
) noexcept {
    return _syscall_impl(
        static_cast<std::uint64_t>(Syscall::FBFlush),
        x,
        y,
        w,
        h
    );
}

inline std::uint64_t gpu_capset_info(GPUCapsetInfo* info) noexcept {
    return _syscall_impl(
        static_cast<std::uint64_t>(Syscall::GPUCapsetInfo),
        reinterpret_cast<std::uint64_t>(info)
    );
}

inline std::uint64_t gpu_capset(GPUCapsetData* data) noexcept {
    return _syscall_impl(
        static_cast<std::uint64_t>(Syscall::GPUCapset),
        reinterpret_cast<std::uint64_t>(data)
    );
}

inline std::uint64_t gpu_context_create(GPUContextCreate* create) noexcept {
    return _syscall_impl(
        static_cast<std::uint64_t>(Syscall::GPUContextCreate),
        reinterpret_cast<std::uint64_t>(create)
    );
}

inline std::uint64_t gpu_context_destroy(std::uint32_t ctxId) noexcept {
    return _syscall_impl(static_cast<std::uint64_t>(Syscall::GPUContextDestroy), ctxId);
}

inline std::uint64_t gpu_resource_create_3d(GPUResourceCreate3D* create) noexcept {
    return _syscall_impl(
        static_cast<std::uint64_t>(Syscall::GPUResourceCreate3D),
        reinterpret_cast<std::uint64_t>(create)
    );
}

inline std::uint64_t gpu_resource_destroy(GPUResourceDestroy* destroy) noexcept {
    return _syscall_impl(
        static_cast<std::uint64_t>(Syscall::GPUResourceDestroy),
        reinterpret_cast<std::uint64_t>(destroy)
    );
}

inline std::uint64_t gpu_resource_assign_uuid(GPUResourceUUID* uuid) noexcept {
    return _syscall_impl(
        static_cast<std::uint64_t>(Syscall::GPUResourceAssignUUID),
        reinterpret_cast<std::uint64_t>(uuid)
    );
}

inline std::uint64_t gpu_submit_3d(GPUSubmit3D* submit) noexcept {
    return _syscall_impl(
        static_cast<std::uint64_t>(Syscall::GPUSubmit3D),
        reinterpret_cast<std::uint64_t>(submit)
    );
}

inline std::uint64_t gpu_wait_fence(GPUWaitFence* wait) noexcept {
    return _syscall_impl(
        static_cast<std::uint64_t>(Syscall::GPUWaitFence),
        reinterpret_cast<std::uint64_t>(wait)
    );
}

// Probe Venus (Vulkan over virtio-gpu) availability and perform a synchronous
// vkEnumerateInstanceVersion round trip against the host renderer. Fills *probe.
inline std::uint64_t gpu_venus_probe(GPUVenusProbe* probe) noexcept {
    return _syscall_impl(
        static_cast<std::uint64_t>(Syscall::GPUVenusProbeCall),
        reinterpret_cast<std::uint64_t>(probe)
    );
}

// Bring up a fuller Vulkan surface over the Venus async ring: create an
// instance, enumerate physical devices, read device 0 properties, and create a
// logical device. Fills *result.
inline std::uint64_t gpu_venus_vulkan(GPUVenusVulkan* result) noexcept {
    return _syscall_impl(
        static_cast<std::uint64_t>(Syscall::GPUVenusVulkanCall),
        reinterpret_cast<std::uint64_t>(result)
    );
}

inline sighandler_t signal(std::uint64_t sig, sighandler_t handler) noexcept {
    return reinterpret_cast<sighandler_t>(_syscall_impl(
        static_cast<std::uint64_t>(Syscall::Signal),
        sig,
        reinterpret_cast<std::uint64_t>(handler)
    ));
}

inline std::uint64_t sigreturn() noexcept {
    return _syscall_impl(static_cast<std::uint64_t>(Syscall::SigReturn));
}

inline std::uint64_t sigprocmask(std::uint64_t how, const std::uint64_t* set, std::uint64_t* oldset) noexcept {
    return syscall_legacy_result(_syscall_impl(
        static_cast<std::uint64_t>(Syscall::Sigprocmask),
        how,
        reinterpret_cast<std::uint64_t>(set),
        reinterpret_cast<std::uint64_t>(oldset)
    ));
}

inline std::uint64_t sigaction(std::uint64_t sig, const SigActionInfo* act, SigActionInfo* oldact) noexcept {
    return syscall_legacy_result(_syscall_impl(
        static_cast<std::uint64_t>(Syscall::Sigaction),
        sig,
        reinterpret_cast<std::uint64_t>(act),
        reinterpret_cast<std::uint64_t>(oldact)
    ));
}

inline std::uint64_t sigaltstack(const SignalStackInfo* stack, SignalStackInfo* oldStack) noexcept {
    return syscall_legacy_result(_syscall_impl(
        static_cast<std::uint64_t>(Syscall::Sigaltstack),
        reinterpret_cast<std::uint64_t>(stack),
        reinterpret_cast<std::uint64_t>(oldStack)
    ));
}

inline std::uint64_t thread_signal(ThreadHandle handle, std::uint64_t sig) noexcept {
    return syscall_legacy_result(_syscall_impl(
        static_cast<std::uint64_t>(Syscall::ThreadSignal),
        handle,
        sig
    ));
}

inline std::uint64_t login(const LoginInfo* info) noexcept {
    if (info == nullptr) {
        return static_cast<std::uint64_t>(-1);
    }

    return _syscall_impl(
        static_cast<std::uint64_t>(Syscall::Login),
        reinterpret_cast<std::uint64_t>(info)
    );
}

inline std::uint64_t login(const LoginInfo& info) noexcept {
    return login(&info);
}

inline std::uint64_t login(const char* username, const char* password) noexcept {
    if (username == nullptr || password == nullptr) {
        return static_cast<std::uint64_t>(-1);
    }

    LoginInfo info = {};

    size_t index = 0;
    while (username[index] != '\0' && index + 1 < sizeof(info.username)) {
        info.username[index] = username[index];
        ++index;
    }
    info.username[index] = '\0';

    index = 0;
    while (password[index] != '\0' && index + 1 < sizeof(info.password)) {
        info.password[index] = password[index];
        ++index;
    }
    info.password[index] = '\0';

    return login(info);
}

inline std::uint64_t logout(std::uint64_t session_id) noexcept {
    return _syscall_impl(static_cast<std::uint64_t>(Syscall::Logout), session_id);
}

inline std::uint64_t getuid() noexcept {
    return _syscall_impl(static_cast<std::uint64_t>(Syscall::GetUID));
}

inline std::uint64_t getgid() noexcept {
    return _syscall_impl(static_cast<std::uint64_t>(Syscall::GetGID));
}

inline std::uint64_t setuid(std::uint64_t uid) noexcept {
    return _syscall_impl(static_cast<std::uint64_t>(Syscall::SetUID), uid);
}

inline std::uint64_t setgid(std::uint64_t gid) noexcept {
    return _syscall_impl(static_cast<std::uint64_t>(Syscall::SetGID), gid);
}

inline std::uint64_t getsessionid() noexcept {
    return _syscall_impl(static_cast<std::uint64_t>(Syscall::GetSessionID));
}

inline std::uint64_t getsessioninfo(std::uint64_t session_id, SessionInfo* info) noexcept {
    return _syscall_impl(
        static_cast<std::uint64_t>(Syscall::GetSessionInfo),
        session_id,
        reinterpret_cast<std::uint64_t>(info)
    );
}

inline std::uint64_t chdir(const char* path) noexcept {
    return syscall_legacy_result(_syscall_impl(
        static_cast<std::uint64_t>(Syscall::Chdir),
        reinterpret_cast<std::uint64_t>(path)
    ));
}

inline char* getcwd(char* buffer, std::size_t size) noexcept {
    return reinterpret_cast<char*>(syscall_legacy_result(_syscall_impl(
        static_cast<std::uint64_t>(Syscall::Getcwd),
        reinterpret_cast<std::uint64_t>(buffer),
        size
    )));
}

inline std::uint64_t mkdir(const char* path, std::uint64_t mode = 0755) noexcept {
    return syscall_legacy_result(_syscall_impl(
        static_cast<std::uint64_t>(Syscall::Mkdir),
        reinterpret_cast<std::uint64_t>(path),
        mode
    ));
}

inline std::uint64_t rmdir(const char* path) noexcept {
    return syscall_legacy_result(_syscall_impl(
        static_cast<std::uint64_t>(Syscall::Rmdir),
        reinterpret_cast<std::uint64_t>(path)
    ));
}

inline std::uint64_t unlink(const char* path) noexcept {
    return syscall_legacy_result(_syscall_impl(
        static_cast<std::uint64_t>(Syscall::Unlink),
        reinterpret_cast<std::uint64_t>(path)
    ));
}

inline std::uint64_t link(const char* oldPath, const char* newPath) noexcept {
    return syscall_legacy_result(_syscall_impl(
        static_cast<std::uint64_t>(Syscall::Link),
        reinterpret_cast<std::uint64_t>(oldPath),
        reinterpret_cast<std::uint64_t>(newPath)
    ));
}

inline std::uint64_t stat(const char* path, Stat* statbuf) noexcept {
    return syscall_legacy_result(_syscall_impl(
        static_cast<std::uint64_t>(Syscall::Stat),
        reinterpret_cast<std::uint64_t>(path),
        reinterpret_cast<std::uint64_t>(statbuf)
    ));
}

inline Handle duplicate_handle(Handle handle) noexcept {
    return _syscall_impl(static_cast<std::uint64_t>(Syscall::Dup), handle);
}

inline Handle duplicate_handle_to(Handle oldHandle, Handle newHandle) noexcept {
    return _syscall_impl(static_cast<std::uint64_t>(Syscall::Dup2), oldHandle, newHandle);
}

inline std::uint64_t dup(Handle handle) noexcept {
    return duplicate_handle(handle);
}

inline std::uint64_t dup2(Handle oldHandle, Handle newHandle) noexcept {
    return duplicate_handle_to(oldHandle, newHandle);
}

inline std::uint64_t pipe(Handle* pipeHandles) noexcept {
    return syscall_legacy_result(_syscall_impl(
        static_cast<std::uint64_t>(Syscall::Pipe),
        reinterpret_cast<std::uint64_t>(pipeHandles)
    ));
}

inline std::uint64_t poll(PollFD* fds, std::uint64_t nfds) noexcept {
    return _syscall_impl(
        static_cast<std::uint64_t>(Syscall::Poll),
        reinterpret_cast<std::uint64_t>(fds),
        nfds
    );
}

// Waits up to timeoutMs for a descriptor to be ready: 0 checks once,
// kPollForever waits until one is (or a signal arrives).
inline constexpr std::uint64_t kPollForever = static_cast<std::uint64_t>(-1);
inline std::uint64_t poll(PollFD* fds, std::uint64_t nfds, std::uint64_t timeoutMs) noexcept {
    return _syscall_impl(
        static_cast<std::uint64_t>(Syscall::Poll),
        reinterpret_cast<std::uint64_t>(fds),
        nfds,
        timeoutMs
    );
}

inline std::uint64_t getppid() noexcept {
    return _syscall_impl(static_cast<std::uint64_t>(Syscall::Getppid));
}

// envp null: the caller's own environment (HOME, PATH, LANG ...). The kernel
// gives a program started with none an empty one, and apps the Store, Files,
// Settings or the Task Manager opened started without HOME (Vesktop could not
// find its settings, launch scripts could not find ~/.local/lib).
inline std::uint64_t spawn(
    const char* path,
    const char* const* argv = nullptr,
    const char* const* envp = nullptr
) noexcept {
    if (!envp) envp = environ;
    return syscall_legacy_result(_syscall_impl(
        static_cast<std::uint64_t>(Syscall::Spawn),
        reinterpret_cast<std::uint64_t>(path),
        reinterpret_cast<std::uint64_t>(argv),
        reinterpret_cast<std::uint64_t>(envp)
    ));
}

// The Task Manager's figures (SysStats): the system, and one record per
// process; the latter returns how many it wrote, *total how many there are.
inline std::uint64_t sys_stats(SysStatsInfo* info) noexcept {
    return _syscall_impl(static_cast<std::uint64_t>(Syscall::SysStats), SysStatsSystem,
                         reinterpret_cast<std::uint64_t>(info));
}

inline std::uint64_t proc_stats(ProcStatsEntry* entries, std::uint64_t capacity, std::uint64_t* total) noexcept {
    return _syscall_impl(static_cast<std::uint64_t>(Syscall::SysStats), SysStatsProcesses,
                         reinterpret_cast<std::uint64_t>(entries), capacity, reinterpret_cast<std::uint64_t>(total));
}

inline std::uint64_t getuserinfo(std::uint64_t uid, UserInfo* info) noexcept {
    return _syscall_impl(
        static_cast<std::uint64_t>(Syscall::GetUserInfo),
        uid,
        reinterpret_cast<std::uint64_t>(info)
    );
}

inline std::uint64_t readdir(
    const char* path,
    DirEntry* entries,
    std::uint64_t count
) noexcept {
    return syscall_legacy_result(_syscall_impl(
        static_cast<std::uint64_t>(Syscall::Readdir),
        reinterpret_cast<std::uint64_t>(path),
        reinterpret_cast<std::uint64_t>(entries),
        count
    ));
}

inline Handle shared_alloc(std::uint64_t size) noexcept {
    return _syscall_impl(static_cast<std::uint64_t>(Syscall::SharedAlloc), size);
}

inline void* shared_map(Handle handle) noexcept {
    return reinterpret_cast<void*>(_syscall_impl(static_cast<std::uint64_t>(Syscall::SharedMap), handle));
}

// Gives process `pid` a handle to the same shared memory; returns the handle's
// value in that process (or -errno).
inline std::uint64_t shared_grant(Handle handle, std::uint64_t pid) noexcept {
    return _syscall_impl(static_cast<std::uint64_t>(Syscall::SharedGrant), handle, pid);
}

inline std::uint64_t shared_free(Handle handle) noexcept {
    return _syscall_impl(static_cast<std::uint64_t>(Syscall::SharedFree), handle);
}

inline Handle surface_create(std::uint32_t width, std::uint32_t height, std::uint32_t format = 0) noexcept {
    return _syscall_impl(static_cast<std::uint64_t>(Syscall::SurfaceCreate), width, height, format);
}

inline void* surface_map(Handle handle) noexcept {
    return reinterpret_cast<void*>(_syscall_impl(static_cast<std::uint64_t>(Syscall::SurfaceMap), handle));
}

inline std::uint64_t surface_commit(
    Handle handle,
    std::uint32_t dirtyX,
    std::uint32_t dirtyY,
    std::uint32_t dirtyWidth,
    std::uint32_t dirtyHeight
) noexcept {
    const std::uint64_t packed = (static_cast<std::uint64_t>(dirtyWidth) << 32) | dirtyHeight;
    return _syscall_impl(static_cast<std::uint64_t>(Syscall::SurfaceCommit), handle, dirtyX, dirtyY, packed);
}

inline std::uint64_t surface_poll(SurfaceInfo* info) noexcept {
    return _syscall_impl(static_cast<std::uint64_t>(Syscall::SurfacePoll), reinterpret_cast<std::uint64_t>(info));
}

inline Handle compositor_create_window(
    Handle compositor,
    std::uint32_t width,
    std::uint32_t height,
    std::uint32_t flags = 0
) noexcept {
    return _syscall_impl(static_cast<std::uint64_t>(Syscall::CompositorCreateWindow), compositor, width, height, flags);
}

inline Handle window_event_queue(Handle window) noexcept {
    return _syscall_impl(static_cast<std::uint64_t>(Syscall::WindowEventQueue), window);
}

inline std::uint64_t window_set_title(Handle window, const char* title) noexcept {
    return _syscall_impl(
        static_cast<std::uint64_t>(Syscall::WindowSetTitle),
        window,
        reinterpret_cast<std::uint64_t>(title)
    );
}

// A surface whose pixels are a GPU buffer: a dma-buf handle (PRIME), the image's
// size, pitch and format. A commit shows it once the GPU has finished drawing
// it. -errno on failure.
inline Handle surface_from_buffer(Handle dmaBuf, std::uint32_t width, std::uint32_t height, std::uint32_t pitch,
                                  std::uint32_t format = 0) noexcept {
    return _syscall_impl(static_cast<std::uint64_t>(Syscall::SurfaceFromBuffer), dmaBuf,
                         (static_cast<std::uint64_t>(width) << 32) | height,
                         (static_cast<std::uint64_t>(pitch) << 32) | format);
}

// Waits until no window shows the surface and the compositor let it go, so
// it can be drawn into again. 0, or -ETIMEDOUT / -EINTR.
inline std::uint64_t surface_wait_idle(Handle surface, std::uint64_t timeoutMs) noexcept {
    return _syscall_impl(static_cast<std::uint64_t>(Syscall::SurfaceWaitIdle), surface, timeoutMs);
}

// The compositor only: a GPU-buffer surface's dma-buf (by the id the window
// list names) as a new File handle; -EINVAL for a shared-memory surface.
inline std::uint64_t surface_export_buffer(std::uint64_t surfaceId) noexcept {
    return _syscall_impl(static_cast<std::uint64_t>(Syscall::SurfaceExportBuffer), surfaceId);
}

inline std::uint64_t window_attach_surface(Handle window, Handle surface) noexcept {
    return _syscall_impl(static_cast<std::uint64_t>(Syscall::WindowAttachSurface), window, surface);
}

inline std::uint64_t compositor_list_windows(WindowInfo* windows, std::uint64_t capacity) noexcept {
    return _syscall_impl(
        static_cast<std::uint64_t>(Syscall::WindowList),
        reinterpret_cast<std::uint64_t>(windows),
        capacity
    );
}

inline std::uint64_t compositor_focus_window(std::uint64_t windowId) noexcept {
    return _syscall_impl(static_cast<std::uint64_t>(Syscall::WindowFocus), windowId);
}

inline std::uint64_t compositor_move_window(std::uint64_t windowId, std::int32_t x, std::int32_t y) noexcept {
    return _syscall_impl(static_cast<std::uint64_t>(Syscall::WindowMove), windowId, static_cast<std::uint64_t>(x), static_cast<std::uint64_t>(y));
}

inline std::uint64_t compositor_resize_window(std::uint64_t windowId, std::int32_t width, std::int32_t height) noexcept {
    return _syscall_impl(static_cast<std::uint64_t>(Syscall::WindowResize), windowId, static_cast<std::uint64_t>(width), static_cast<std::uint64_t>(height));
}

// Maximize puts the content at (maxX, maxY), maxWidth x maxHeight; with no
// size the kernel uses the screen less 16 px on each side.
inline std::uint64_t compositor_control_window(std::uint64_t windowId, WindowControlAction action, std::int32_t maxX = 0,
                                               std::int32_t maxY = 0, std::int32_t maxWidth = 0,
                                               std::int32_t maxHeight = 0) noexcept {
    const std::uint64_t xy = static_cast<std::uint32_t>(maxX) | (static_cast<std::uint64_t>(static_cast<std::uint32_t>(maxY)) << 32);
    return _syscall_impl(static_cast<std::uint64_t>(Syscall::WindowControl), windowId, static_cast<std::uint64_t>(action),
                         xy, static_cast<std::uint64_t>(maxWidth), static_cast<std::uint64_t>(maxHeight));
}

// Asks the compositor to show `window` (the program's own handle) over the
// whole screen without its frame, or to bring it back; the window gets a
// Resized event when it is done (WindowStateFullscreen in its state).
inline std::uint64_t window_request_fullscreen(Handle window, bool fullscreen) noexcept {
    return _syscall_impl(static_cast<std::uint64_t>(Syscall::WindowControl), window,
                         static_cast<std::uint64_t>(fullscreen ? WindowControlAction::RequestFullscreen
                                                               : WindowControlAction::RequestWindowed),
                         0, 0, 0);
}

inline Handle queue_create() noexcept {
    return _syscall_impl(static_cast<std::uint64_t>(Syscall::QueueCreate));
}

inline std::uint64_t queue_send(Handle handle, const IPCMessage* message, bool wait = true) noexcept {
    return _syscall_impl(
        static_cast<std::uint64_t>(Syscall::QueueSend),
        handle,
        reinterpret_cast<std::uint64_t>(message),
        wait ? 1 : 0
    );
}

inline std::uint64_t queue_receive(Handle handle, IPCMessage* message, bool wait = true) noexcept {
    return _syscall_impl(
        static_cast<std::uint64_t>(Syscall::QueueReceive),
        handle,
        reinterpret_cast<std::uint64_t>(message),
        wait ? 1 : 0
    );
}

inline std::uint64_t queue_reply(
    Handle handle,
    std::uint64_t requestId,
    const void* data,
    std::uint64_t size
) noexcept {
    return _syscall_impl(
        static_cast<std::uint64_t>(Syscall::QueueReply),
        handle,
        requestId,
        reinterpret_cast<std::uint64_t>(data),
        size
    );
}

inline std::uint64_t queue_request(
    Handle handle,
    const IPCMessage* request,
    void* response,
    std::uint64_t responseCapacity,
    std::uint64_t* responseSize = nullptr
) noexcept {
    return _syscall_impl(
        static_cast<std::uint64_t>(Syscall::QueueRequest),
        handle,
        reinterpret_cast<std::uint64_t>(request),
        reinterpret_cast<std::uint64_t>(response),
        responseCapacity,
        reinterpret_cast<std::uint64_t>(responseSize)
    );
}

inline std::uint64_t service_register(const char* name, Handle queueHandle) noexcept {
    return _syscall_impl(
        static_cast<std::uint64_t>(Syscall::ServiceRegister),
        reinterpret_cast<std::uint64_t>(name),
        queueHandle
    );
}

inline Handle service_connect(const char* name) noexcept {
    return _syscall_impl(
        static_cast<std::uint64_t>(Syscall::ServiceConnect),
        reinterpret_cast<std::uint64_t>(name)
    );
}

inline Handle event_queue_create() noexcept {
    return queue_create();
}

inline std::uint64_t event_push(Handle handle, const IPCMessage* message, bool wait = true) noexcept {
    return queue_send(handle, message, wait);
}

inline std::uint64_t event_wait(Handle handle, IPCMessage* message) noexcept {
    return queue_receive(handle, message, true);
}

inline std::uint64_t event_poll(Handle handle, IPCMessage* message) noexcept {
    return queue_receive(handle, message, false);
}

inline IPCMessage make_event_message(const Event& event) noexcept {
    IPCMessage message = {};
    message.flags = IPC_MESSAGE_EVENT;
    message.size = sizeof(Event);

    const auto* source = reinterpret_cast<const uint8_t*>(&event);
    for (size_t i = 0; i < sizeof(Event); ++i) {
        message.data[i] = source[i];
    }
    return message;
}

inline bool event_from_message(const IPCMessage& message, Event* event) noexcept {
    if (event == nullptr || (message.flags & IPC_MESSAGE_EVENT) == 0 || message.size < sizeof(Event)) {
        return false;
    }

    auto* destination = reinterpret_cast<uint8_t*>(event);
    for (size_t i = 0; i < sizeof(Event); ++i) {
        destination[i] = message.data[i];
    }
    return true;
}

// Compositor only: queue an input event on a window.
inline std::uint64_t window_post_event(std::uint64_t windowId, const Event* event) noexcept {
    return _syscall_impl(
        static_cast<std::uint64_t>(Syscall::WindowPostEvent),
        windowId,
        reinterpret_cast<std::uint64_t>(event)
    );
}

inline std::uint64_t event_push(Handle handle, const Event* event, bool wait = true) noexcept {
    if (event == nullptr) {
        return static_cast<std::uint64_t>(-1);
    }

    const IPCMessage message = make_event_message(*event);
    return queue_send(handle, &message, wait);
}

inline std::uint64_t event_wait(Handle handle, Event* event) noexcept {
    if (event == nullptr) {
        return static_cast<std::uint64_t>(-1);
    }

    IPCMessage message = {};
    if (queue_receive(handle, &message, true) == static_cast<std::uint64_t>(-1)) {
        return static_cast<std::uint64_t>(-1);
    }
    return event_from_message(message, event) ? 0 : static_cast<std::uint64_t>(-1);
}

inline std::uint64_t event_poll(Handle handle, Event* event) noexcept {
    if (event == nullptr) {
        return static_cast<std::uint64_t>(-1);
    }

    IPCMessage message = {};
    if (queue_receive(handle, &message, false) == static_cast<std::uint64_t>(-1)) {
        return static_cast<std::uint64_t>(-1);
    }
    return event_from_message(message, event) ? 0 : static_cast<std::uint64_t>(-1);
}
}
