// Sockets: IPv4, TCP and UDP, as Zandex has them. The numbers and structures
// a program uses are Linux's; the host's are its own.

#include "host.hpp"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#endif

namespace host {

#ifdef _WIN32
using NativeSocket = SOCKET;
using NativePoll = WSAPOLLFD;
using Length = int;
constexpr NativeSocket kNoSocket = INVALID_SOCKET;
#define HOST_ERROR(name) WSA##name
#else
using NativeSocket = int;
using NativePoll = struct pollfd;
using Length = socklen_t;
constexpr NativeSocket kNoSocket = -1;
#define HOST_ERROR(name) name
#endif

struct Socket {
    int references;
    NativeSocket native;
    bool stream;
    bool nonBlocking;
    bool timed;             // it has a receive or send timeout
};

namespace {

// sockaddr_in as Zandex has it.
struct Address {
    std::uint16_t family;
    std::uint16_t port;     // these two in network order
    std::uint32_t ip;
    std::uint8_t zero[8];
};
static_assert(sizeof(Address) == 16);

struct Time {
    std::int64_t seconds;
    std::int64_t microseconds;
};

constexpr std::uint64_t kInet = 2;
constexpr std::uint64_t kNonBlock = 04000;
constexpr std::uint64_t kCloseOnExec = 02000000;
constexpr std::uint64_t kPeek = 0x02;
constexpr std::uint64_t kDontWait = 0x40;

int last_error() {
#ifdef _WIN32
    return WSAGetLastError();
#else
    return errno;
#endif
}

int translate(int native) {
    switch (native) {
    case 0: return 0;
    case HOST_ERROR(EINTR): return kInterrupted;
    case HOST_ERROR(EWOULDBLOCK): return kAgain;
    case HOST_ERROR(EINPROGRESS): return kInProgress;
    case HOST_ERROR(EALREADY): return kAlready;
    case HOST_ERROR(EACCES): return kAccess;
    case HOST_ERROR(EBADF): return kBadHandle;
    case HOST_ERROR(EINVAL): return kInvalid;
    case HOST_ERROR(EMFILE): return kTooManyFiles;
    case HOST_ERROR(ENOTSOCK): return kNotSocket;
    case HOST_ERROR(EDESTADDRREQ): return kNeedsAddress;
    case HOST_ERROR(EMSGSIZE): return kMessageSize;
    case HOST_ERROR(EPROTOTYPE): return kWrongProtocol;
    case HOST_ERROR(ENOPROTOOPT): return kNoOption;
    case HOST_ERROR(EPROTONOSUPPORT): return kNoProtocol;
    case HOST_ERROR(EOPNOTSUPP): return kNotSupported;
    case HOST_ERROR(EAFNOSUPPORT): return kNoFamily;
    case HOST_ERROR(EADDRINUSE): return kAddressInUse;
    case HOST_ERROR(EADDRNOTAVAIL): return kNoAddress;
    case HOST_ERROR(ENETDOWN):
    case HOST_ERROR(ENETUNREACH): return kNetUnreachable;
    case HOST_ERROR(ECONNABORTED): return kAborted;
    case HOST_ERROR(ECONNRESET): return kReset;
    case HOST_ERROR(ENOBUFS): return kNoMemory;
    case HOST_ERROR(EISCONN): return kConnected;
    case HOST_ERROR(ENOTCONN): return kNotConnected;
    case HOST_ERROR(ETIMEDOUT): return kTimedOut;
    case HOST_ERROR(ECONNREFUSED): return kRefused;
    case HOST_ERROR(EHOSTUNREACH): return kHostUnreachable;
#ifdef _WIN32
    case WSAESHUTDOWN: return kBrokenPipe;
#else
    case EPIPE: return kBrokenPipe;
    case ENOMEM: return kNoMemory;
#endif
    default: return kIo;
    }
}

int failure() {
    return -translate(last_error());
}

void close_native(NativeSocket native) {
    if (native != kNoSocket) {
#ifdef _WIN32
        closesocket(native);
#else
        ::close(native);
#endif
    }
}

bool set_blocking(NativeSocket native, bool blocking) {
#ifdef _WIN32
    u_long on = blocking ? 0 : 1;
    return ioctlsocket(native, FIONBIO, &on) == 0;
#else
    const int flags = ::fcntl(native, F_GETFL);
    return flags >= 0 && ::fcntl(native, F_SETFL, blocking ? flags & ~O_NONBLOCK : flags | O_NONBLOCK) == 0;
#endif
}

void prepare(NativeSocket native) {
#ifndef _WIN32
    ::fcntl(native, F_SETFD, FD_CLOEXEC);
#ifdef SO_NOSIGPIPE
    const int on = 1;
    ::setsockopt(native, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof(on));
#endif
#else
    SetHandleInformation(reinterpret_cast<HANDLE>(native), HANDLE_FLAG_INHERIT, 0);
#endif
}

int poll_native(NativePoll* fds, unsigned count, int timeout) {
#ifdef _WIN32
    return WSAPoll(fds, count, timeout);
#else
    return ::poll(fds, count, timeout);
#endif
}

NativePoll poll_entry(NativeSocket native, int events) {
    NativePoll entry = {};
    entry.fd = native;
    entry.events = static_cast<short>(((events & kPollIn) ? POLLIN : 0) | ((events & kPollOut) ? POLLOUT : 0));
    return entry;
}

int events_of(const NativePoll& entry) {
    return ((entry.revents & POLLIN) ? kPollIn : 0) | ((entry.revents & POLLOUT) ? kPollOut : 0) |
           ((entry.revents & POLLERR) ? kPollError : 0) | ((entry.revents & POLLHUP) ? kPollHangUp : 0) |
           ((entry.revents & POLLNVAL) ? kPollInvalid : 0);
}

bool read_address(std::uint64_t from, sockaddr_in* out) {
    Address address;
    SDL_memcpy(&address, reinterpret_cast<const void*>(from), sizeof(address));
    *out = {};
    out->sin_family = AF_INET;
    out->sin_port = address.port;
    out->sin_addr.s_addr = address.ip;
    return address.family == kInet;
}

Address address_of(const sockaddr_in& in) {
    Address out = {};
    out.family = kInet;
    out.port = in.sin_port;
    out.ip = in.sin_addr.s_addr;
    return out;
}

// To an address and its length as accept and getsockname take them.
std::int64_t give_address(const sockaddr_in& in, void* to, std::uint32_t* length) {
    if (!to || !length) {
        return -kInvalid;
    }
    const Address address = address_of(in);
    SDL_memcpy(to, &address, *length < sizeof(address) ? *length : sizeof(address));
    *length = sizeof(address);
    return 0;
}

Socket* make(NativeSocket native, bool stream) {
    Socket* socket = static_cast<Socket*>(SDL_calloc(1, sizeof(Socket)));
    if (!socket) {
        close_native(native);
        return nullptr;
    }
    prepare(native);
    *socket = { 1, native, stream, false, false };
    return socket;
}

// ---- waiting ------------------------------------------------------------------------
//
// One thread waits for the sockets that polls elsewhere are waiting for. It
// sleeps in the system's own poll, with a socket of its own that says when
// the list has changed.

SocketWatch* gWatches;
std::uint64_t gSerial;
NativeSocket gBell = kNoSocket;     // connected to itself
bool gWatching;

void ring() {
    const char byte = 0;
    ::send(gBell, &byte, 1, 0);
}

int SDLCALL watch_sockets(void*) {
    constexpr int kMost = 256;
    static NativePoll fds[kMost];
    static std::uint64_t serials[kMost];
    for (;;) {
        fds[0] = poll_entry(gBell, kPollIn);
        unsigned count = 1;
        SDL_LockMutex(lock);
        for (const SocketWatch* watch = gWatches; watch && count < kMost; watch = watch->next) {
            if (!watch->fired) {
                fds[count] = poll_entry(watch->socket->native, watch->events);
                serials[count++] = watch->serial;
            }
        }
        SDL_UnlockMutex(lock);
        if (poll_native(fds, count, -1) < 0) {
            SDL_Delay(1);       // interrupted, or a socket went away meanwhile
        }
        char bytes[64];
        while (fds[0].revents != 0 && ::recv(gBell, bytes, sizeof(bytes), 0) > 0) {
        }
        bool any = false;
        SDL_LockMutex(lock);
        for (SocketWatch* watch = gWatches; watch; watch = watch->next) {
            for (unsigned i = 1; i < count; ++i) {
                if (serials[i] == watch->serial && fds[i].revents != 0) {
                    watch->fired = any = true;
                }
            }
        }
        if (any) {
            SDL_BroadcastCondition(changed);
        }
        SDL_UnlockMutex(lock);
    }
}

// With the lock held.
bool start_network() {
    if (gWatching) {
        return true;
    }
#ifdef _WIN32
    WSADATA data;
    if (WSAStartup(MAKEWORD(2, 2), &data) != 0) {
        return false;
    }
#endif
    sockaddr_in self = {};
    self.sin_family = AF_INET;
    self.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    Length length = sizeof(self);
    gBell = ::socket(AF_INET, SOCK_DGRAM, 0);
    if (gBell == kNoSocket || ::bind(gBell, reinterpret_cast<sockaddr*>(&self), sizeof(self)) != 0 ||
        ::getsockname(gBell, reinterpret_cast<sockaddr*>(&self), &length) != 0 ||
        ::connect(gBell, reinterpret_cast<sockaddr*>(&self), sizeof(self)) != 0 || !set_blocking(gBell, false)) {
        close_native(gBell);
        gBell = kNoSocket;
        return false;
    }
    prepare(gBell);
    SDL_Thread* thread = SDL_CreateThread(watch_sockets, "sockets", nullptr);
    if (!thread) {
        close_native(gBell);
        gBell = kNoSocket;
        return false;
    }
    SDL_DetachThread(thread);
    gWatching = true;
    return true;
}

// ---- options ------------------------------------------------------------------------

// The host's name of a Zandex option that is a plain int, or false.
bool option_of(std::uint64_t level, std::uint64_t name, int* hostLevel, int* hostName) {
    static const struct {
        std::uint8_t level, name;
        int hostLevel, hostName;
    } kOptions[] = {
        { 1, 2, SOL_SOCKET, SO_REUSEADDR }, { 1, 3, SOL_SOCKET, SO_TYPE },      { 1, 6, SOL_SOCKET, SO_BROADCAST },
        { 1, 7, SOL_SOCKET, SO_SNDBUF },    { 1, 8, SOL_SOCKET, SO_RCVBUF },    { 1, 9, SOL_SOCKET, SO_KEEPALIVE },
        { 6, 1, IPPROTO_TCP, TCP_NODELAY }, { 0, 2, IPPROTO_IP, IP_TTL },
    };
    for (const auto& option : kOptions) {
        if (option.level == level && option.name == name) {
            *hostLevel = option.hostLevel;
            *hostName = option.hostName;
            return true;
        }
    }
    return false;
}

constexpr std::uint64_t kOptError = 4;
constexpr std::uint64_t kOptLinger = 13;
constexpr std::uint64_t kOptReceiveTime = 20;
constexpr std::uint64_t kOptSendTime = 21;

std::int64_t set_option(Socket* socket, std::uint64_t level, std::uint64_t name, const void* value,
                        std::uint64_t length) {
    int hostLevel = 0;
    int hostName = 0;
    int number = 0;
    if (!value || length < sizeof(int)) {
        return -kInvalid;
    }
    SDL_memcpy(&number, value, sizeof(number));
    const auto set = [&](int option, const auto& data) {
        return ::setsockopt(socket->native, SOL_SOCKET, option, reinterpret_cast<const char*>(&data), sizeof(data)) == 0
                   ? 0
                   : failure();
    };
    if (level == 1 && name == kOptLinger && length >= 2 * sizeof(int)) {
        int seconds = 0;
        SDL_memcpy(&seconds, static_cast<const char*>(value) + sizeof(int), sizeof(seconds));
        struct linger linger = {};
        linger.l_onoff = number != 0 ? 1 : 0;
        linger.l_linger = static_cast<decltype(linger.l_linger)>(seconds);
        return set(SO_LINGER, linger);
    }
    if (level == 1 && (name == kOptReceiveTime || name == kOptSendTime) && length >= sizeof(Time)) {
        Time time;
        SDL_memcpy(&time, value, sizeof(time));
        socket->timed = true;
#ifdef _WIN32
        DWORD native = static_cast<DWORD>(time.seconds * 1000 + (time.microseconds + 999) / 1000);
#else
        struct timeval native = {};
        native.tv_sec = static_cast<decltype(native.tv_sec)>(time.seconds);
        native.tv_usec = static_cast<decltype(native.tv_usec)>(time.microseconds);
#endif
        return set(name == kOptReceiveTime ? SO_RCVTIMEO : SO_SNDTIMEO, native);
    }
    if (!option_of(level, name, &hostLevel, &hostName) || hostName == SO_TYPE) {
        return -kNoOption;
    }
#ifdef _WIN32
    // There it lets two programs have one port; what it is for elsewhere
    // (a port whose last connection is still closing) Windows allows anyway.
    if (hostLevel == SOL_SOCKET && hostName == SO_REUSEADDR) {
        return 0;
    }
#endif
    return ::setsockopt(socket->native, hostLevel, hostName, reinterpret_cast<const char*>(&number), sizeof(number)) == 0
               ? 0
               : failure();
}

std::int64_t get_option(Socket* socket, std::uint64_t level, std::uint64_t name, void* value, std::uint32_t* length) {
    int hostLevel = SOL_SOCKET;
    int hostName = SO_ERROR;
    const bool error = level == 1 && name == kOptError;
    if (!value || !length || *length < sizeof(int)) {
        return -kInvalid;
    }
    if (!error && !option_of(level, name, &hostLevel, &hostName)) {
        return -kNoOption;
    }
    int number = 0;
    Length size = sizeof(number);
    if (::getsockopt(socket->native, hostLevel, hostName, reinterpret_cast<char*>(&number), &size) != 0) {
        return failure();
    }
    number = error ? translate(number) : hostLevel == SOL_SOCKET && hostName == SO_TYPE ? (socket->stream ? 1 : 2) : number;
    SDL_memcpy(value, &number, sizeof(number));
    *length = sizeof(number);
    return 0;
}

// ---- data ---------------------------------------------------------------------------

// Whether a call that must not wait would. (Windows has no flag for it.)
bool would_wait(Socket* socket, std::uint64_t flags, int events) {
    return (flags & kDontWait) != 0 && !socket->nonBlocking && socket_ready(socket, events) == 0;
}

std::int64_t transferred(Socket* socket, std::int64_t n) {
    if (n >= 0) {
        return n;
    }
    const int code = translate(last_error());
#ifdef _WIN32
    // A receive timeout is Linux's EAGAIN; UDP hears "nobody there" as a reset.
    if (code == kTimedOut && socket->timed) {
        return -kAgain;
    }
    if (code == kReset && !socket->stream) {
        return -kRefused;
    }
#endif
    (void)socket;
    return -code;
}

int clamp(std::uint64_t count) {
    return count > 0x40000000ull ? 0x40000000 : static_cast<int>(count);
}

std::int64_t send(Socket* socket, const void* data, std::uint64_t count, std::uint64_t flags, std::uint64_t to) {
    if (would_wait(socket, flags, kPollOut)) {
        return -kAgain;
    }
#ifdef MSG_NOSIGNAL
    constexpr int native = MSG_NOSIGNAL;
#else
    constexpr int native = 0;
#endif
    if (to == 0 || socket->stream) {
        return transferred(socket, ::send(socket->native, static_cast<const char*>(data),
                                          static_cast<decltype(sizeof(0))>(clamp(count)), native));
    }
    sockaddr_in address;
    if (!read_address(to, &address)) {
        return -kNoFamily;
    }
    return transferred(socket, ::sendto(socket->native, static_cast<const char*>(data),
                                        static_cast<decltype(sizeof(0))>(clamp(count)), native,
                                        reinterpret_cast<sockaddr*>(&address), sizeof(address)));
}

std::int64_t receive(Socket* socket, void* data, std::uint64_t count, std::uint64_t flags, std::uint64_t from) {
    if (would_wait(socket, flags, kPollIn)) {
        return -kAgain;
    }
    sockaddr_in address = {};
    Length length = sizeof(address);
    std::int64_t got = ::recvfrom(socket->native, static_cast<char*>(data), static_cast<decltype(sizeof(0))>(clamp(count)),
                                  (flags & kPeek) ? MSG_PEEK : 0, reinterpret_cast<sockaddr*>(&address), &length);
#ifdef _WIN32
    // A datagram longer than the buffer: cut off, not an error.
    if (got < 0 && WSAGetLastError() == WSAEMSGSIZE && !socket->stream) {
        got = clamp(count);
    }
#endif
    if (got >= 0 && from != 0) {
        if (socket->stream) {
            length = sizeof(address);
            ::getpeername(socket->native, reinterpret_cast<sockaddr*>(&address), &length);
        }
        const Address source = address_of(address);
        SDL_memcpy(reinterpret_cast<void*>(from), &source, sizeof(source));
    }
    return transferred(socket, got);
}

std::int64_t connect(Socket* socket, std::uint64_t to, std::uint64_t length) {
    sockaddr_in address;
    if (to == 0 || length < sizeof(Address)) {
        return -kInvalid;
    }
    if (!read_address(to, &address)) {
        return -kNoFamily;
    }
    if (::connect(socket->native, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == 0) {
        return 0;
    }
    const int code = translate(last_error());
    return -(code == kAgain ? kInProgress : code);      // Windows' word for it
}

}  // namespace

std::int64_t socket_create(std::uint64_t domain, std::uint64_t type, std::uint64_t protocol, Socket** out) {
    if (domain != kInet) {
        return -kNoFamily;
    }
    const std::uint64_t kind = type & ~(kNonBlock | kCloseOnExec);
    const bool stream = kind == 1;
    if (!stream && kind != 2) {
        return -kNotSupported;      // raw sockets are the system's
    }
    if (protocol != 0 && protocol != static_cast<std::uint64_t>(stream ? 6 : 17)) {
        return -kNoProtocol;
    }
    SDL_LockMutex(lock);
    const bool ready = start_network();
    SDL_UnlockMutex(lock);
    if (!ready) {
        return -kNetUnreachable;
    }
    const NativeSocket native = ::socket(AF_INET, stream ? SOCK_STREAM : SOCK_DGRAM, 0);
    if (native == kNoSocket) {
        return failure();
    }
    Socket* socket = make(native, stream);
    if (!socket) {
        return -kNoMemory;
    }
    if ((type & kNonBlock) != 0) {
        socket->nonBlocking = set_blocking(native, false);
    }
    *out = socket;
    return 0;
}

void socket_retain(Socket* socket) {
    ++socket->references;
}

void socket_release(Socket* socket) {
    SDL_LockMutex(lock);
    const bool last = --socket->references == 0;
    SDL_UnlockMutex(lock);
    if (last) {
        close_native(socket->native);
        SDL_free(socket);
    }
}

void socket_close(Socket* socket) {
    SDL_LockMutex(lock);
    const bool used = socket->references > 1;
    SDL_UnlockMutex(lock);
    if (used) {
        // Another thread is in a call on it, which ends with this.
#ifdef _WIN32
        ::shutdown(socket->native, SD_BOTH);
#else
        ::shutdown(socket->native, SHUT_RDWR);
#endif
    }
    socket_release(socket);
}

std::int64_t socket_accept(Socket* socket, void* address, std::uint32_t* length, Socket** out) {
    sockaddr_in from = {};
    Length size = sizeof(from);
    const NativeSocket native = ::accept(socket->native, reinterpret_cast<sockaddr*>(&from), &size);
    if (native == kNoSocket) {
        return transferred(socket, -1);
    }
    if (socket->nonBlocking) {
        set_blocking(native, true);     // some systems hand it down; Zandex does not
    }
    *out = make(native, true);
    if (!*out) {
        return -kNoMemory;
    }
    if (address && length) {
        give_address(from, address, length);
    }
    return 0;
}

int socket_ready(Socket* socket, int events) {
    NativePoll entry = poll_entry(socket->native, events);
    return poll_native(&entry, 1, 0) > 0 ? events_of(entry) : 0;
}

void socket_watch(SocketWatch* watch, Socket* socket, int events) {
    *watch = { gWatches, socket, ++gSerial, events, false };
    gWatches = watch;
    ring();
}

void socket_unwatch(SocketWatch* watch) {
    for (SocketWatch** link = &gWatches; *link; link = &(*link)->next) {
        if (*link == watch) {
            *link = watch->next;
            break;
        }
    }
    ring();     // or the system's poll would hold on to a socket closed next
}

std::int64_t socket_call(std::Syscall call, Socket* socket, std::uint64_t a, std::uint64_t b, std::uint64_t c,
                         std::uint64_t d) {
    using Call = std::Syscall;
    switch (call) {
    case Call::Bind: {
        sockaddr_in address;
        if (a == 0 || b < sizeof(Address)) {
            return -kInvalid;
        }
        if (!read_address(a, &address)) {
            return -kNoFamily;
        }
        return ::bind(socket->native, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == 0 ? 0 : failure();
    }
    case Call::Connect:
        return connect(socket, a, b);
    case Call::Listen:
        return ::listen(socket->native, a == 0 ? 1 : clamp(a)) == 0 ? 0 : failure();
    case Call::Send:
    case Call::SendTo:
        return send(socket, reinterpret_cast<const void*>(a), b, c, call == Call::SendTo ? d : 0);
    case Call::Recv:
    case Call::RecvFrom:
        return receive(socket, reinterpret_cast<void*>(a), b, c, call == Call::RecvFrom ? d : 0);
    case Call::Shutdown:
        // 0, 1 and 2 are read, write and both everywhere.
        return a > 2 ? -kInvalid : ::shutdown(socket->native, static_cast<int>(a)) == 0 ? 0 : failure();
    case Call::GetSockOpt:
        return get_option(socket, a, b, reinterpret_cast<void*>(c), reinterpret_cast<std::uint32_t*>(d));
    case Call::SetSockOpt:
        return set_option(socket, a, b, reinterpret_cast<const void*>(c), d);
    case Call::GetSockName:
    case Call::GetPeerName: {
        sockaddr_in address = {};
        Length length = sizeof(address);
        sockaddr* to = reinterpret_cast<sockaddr*>(&address);
        const int status = call == Call::GetSockName ? ::getsockname(socket->native, to, &length)
                                                     : ::getpeername(socket->native, to, &length);
        // Windows has no name for a socket without one; elsewhere it is zeros.
        if (status != 0 && (call == Call::GetPeerName || translate(last_error()) != kInvalid)) {
            return failure();
        }
        return give_address(address, reinterpret_cast<void*>(a), reinterpret_cast<std::uint32_t*>(b));
    }
    case Call::Fcntl:
        switch (a) {
        case 3:     // F_GETFL
            return 2 | (socket->nonBlocking ? static_cast<std::int64_t>(kNonBlock) : 0);
        case 4:     // F_SETFL
            if (!set_blocking(socket->native, (b & kNonBlock) == 0)) {
                return failure();
            }
            socket->nonBlocking = (b & kNonBlock) != 0;
            return 0;
        case 1:     // F_GETFD, F_SETFD: no other program gets it anyway
            return 1;
        case 2:
            return 0;
        default:
            return -kInvalid;
        }
    default:
        return -kNoSyscall;
    }
}

}  // namespace host
