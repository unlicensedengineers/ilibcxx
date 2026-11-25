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
    WindowStateClosed = 1 << 3
};

enum class WindowControlAction : std::uint32_t {
    Restore = 0,
    Minimize = 1,
    Maximize = 2,
    Close = 3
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
    Moved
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
    Socket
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
};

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

inline std::uint64_t spawn(
    const char* path,
    const char* const* argv = nullptr,
    const char* const* envp = nullptr
) noexcept {
    return syscall_legacy_result(_syscall_impl(
        static_cast<std::uint64_t>(Syscall::Spawn),
        reinterpret_cast<std::uint64_t>(path),
        reinterpret_cast<std::uint64_t>(argv),
        reinterpret_cast<std::uint64_t>(envp)
    ));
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
