// audio-manager's part (<instantos/audio.h>): each stream a program opens is
// a ring in its memory, which SDL's audio thread empties at the device's
// pace. SDL converts and mixes, and follows the system's default output.

#include "host.hpp"

#include <instantos/audio.h>

namespace host {

namespace {

struct Sound {
    Sound* next;
    std::uint32_t id;
    Region* region;
    ia_ring* ring;
    SDL_AudioStream* stream;
    float gain;             // the program's, 0 to 1
    bool running;           // it has had something to play since the last end
    bool flushed;
};

// All under gLock but the ring, which is shared with the audio thread.
SDL_Mutex* gLock;
Sound* gSounds;
std::uint32_t gNextId = 1;
std::uint32_t gVolume = 100;
bool gMuted;
SDL_AtomicInt gUnderruns;
SDL_InitState gStart;
bool gHasAudio;

void SDLCALL start_on_main(void*) {
    gHasAudio = SDL_InitSubSystem(SDL_INIT_AUDIO);
    if (!gHasAudio) {
        log("no sound: %s", SDL_GetError());
    }
}

void start() {
    if (SDL_ShouldInit(&gStart)) {
        gLock = SDL_CreateMutex();
        SDL_RunOnMainThread(start_on_main, nullptr, true);
        SDL_SetInitialized(&gStart, true);
    }
}

// Whether there is anything to play on now.
bool has_device() {
    int count = 0;
    SDL_AudioDeviceID* devices = gHasAudio ? SDL_GetAudioPlaybackDevices(&count) : nullptr;
    SDL_free(devices);
    return count > 0;
}

// The audio thread wants `wanted` more bytes.
void SDLCALL play(void* raw, SDL_AudioStream* stream, int wanted, int) {
    Sound* sound = static_cast<Sound*>(raw);
    ia_ring* ring = sound->ring;
    if (ring->paused || wanted <= 0) {
        return;     // silence
    }
    const std::uint64_t at = ring->read_pos;
    const std::uint64_t ready = __atomic_load_n(&ring->write_pos, __ATOMIC_ACQUIRE) - at;
    std::uint32_t frames = (static_cast<std::uint32_t>(wanted) + ring->frame_bytes - 1) / ring->frame_bytes;
    const bool dry = ready < frames;
    if (dry) {
        frames = static_cast<std::uint32_t>(ready);
    }
    if (frames > 0 && ready <= ring->capacity) {
        const std::uint8_t* data = reinterpret_cast<const std::uint8_t*>(ring) + ring->data_offset;
        const std::uint32_t offset = static_cast<std::uint32_t>(at % ring->capacity);
        const std::uint32_t first = frames < ring->capacity - offset ? frames : ring->capacity - offset;
        SDL_PutAudioStreamData(stream, data + offset * ring->frame_bytes, static_cast<int>(first * ring->frame_bytes));
        if (frames > first) {
            SDL_PutAudioStreamData(stream, data, static_cast<int>((frames - first) * ring->frame_bytes));
        }
        sound->running = true;
        sound->flushed = false;
        __atomic_store_n(&ring->read_pos, at + frames, __ATOMIC_RELEASE);
        __atomic_add_fetch(&ring->read_seq, 1, __ATOMIC_SEQ_CST);
        futex_changed();
    }
    if (dry && ring->draining && !sound->flushed) {
        SDL_FlushAudioStream(stream);   // the last samples, which resampling held back
        sound->flushed = true;
        sound->running = false;
    } else if (dry && !ring->draining && sound->running) {
        ring->underruns = ring->underruns + 1;
        SDL_AddAtomicInt(&gUnderruns, 1);
        sound->running = false;     // once for each time it runs dry
    }
}

void apply_gain(Sound* sound) {
    SDL_SetAudioStreamGain(sound->stream, gMuted ? 0.0f : sound->gain * static_cast<float>(gVolume) / 100.0f);
}

Sound* find(std::uint32_t id) {
    for (Sound* sound = gSounds; sound; sound = sound->next) {
        if (sound->id == id) {
            return sound;
        }
    }
    return nullptr;
}

int open(const ia_request& request, ia_reply* reply) {
    const bool floats = request.format == IA_FORMAT_F32;
    if (request.rate < 8000 || request.rate > 192000 || request.channels < 1 || request.channels > 2 ||
        (!floats && request.format != IA_FORMAT_S16)) {
        return IA_ERR_INVALID;
    }
    if (!gHasAudio) {
        return IA_ERR_NO_DEVICE;
    }
    std::uint32_t frames = request.frames ? request.frames : request.rate / 5;
    frames = frames < request.rate / 25 ? request.rate / 25 : frames > request.rate * 4 ? request.rate * 4 : frames;
    const std::uint32_t frameBytes = request.channels * (floats ? 4 : 2);
    const std::uint32_t bytes = IA_RING_DATA_OFFSET + frames * frameBytes;
    Sound* sound = static_cast<Sound*>(SDL_calloc(1, sizeof(Sound)));
    Region* region = static_cast<Region*>(SDL_calloc(1, sizeof(Region)));
    ia_ring* ring = static_cast<ia_ring*>(SDL_aligned_alloc(64, bytes));
    if (!sound || !region || !ring) {
        SDL_free(sound);
        SDL_free(region);
        SDL_aligned_free(ring);
        return IA_ERR_NO_MEMORY;
    }
    SDL_memset(ring, 0, bytes);
    ring->magic = IA_RING_MAGIC;
    ring->version = IA_VERSION;
    ring->rate = request.rate;
    ring->channels = request.channels;
    ring->format = request.format;
    ring->frame_bytes = frameBytes;
    ring->capacity = frames;
    ring->data_offset = IA_RING_DATA_OFFSET;
    *region = { 1, ring };
    sound->region = region;
    sound->ring = ring;
    sound->gain = 1.0f;

    const SDL_AudioSpec spec = { floats ? SDL_AUDIO_F32 : SDL_AUDIO_S16, static_cast<int>(request.channels),
                                 static_cast<int>(request.rate) };
    sound->stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, play, sound);
    std::uint64_t handle = 0;
    if (sound->stream) {
        handle = region_handle(region);
    } else {
        log("no sound: %s", SDL_GetError());
    }
    if (!sound->stream || std::syscall_failed(handle)) {
        SDL_DestroyAudioStream(sound->stream);
        SDL_LockMutex(lock);
        region_release(region);
        SDL_UnlockMutex(lock);
        const int status = sound->stream ? IA_ERR_NO_MEMORY : IA_ERR_NO_DEVICE;
        SDL_free(sound);
        return status;
    }
    sound->id = gNextId++;
    sound->next = gSounds;
    gSounds = sound;
    apply_gain(sound);
    SDL_ResumeAudioStreamDevice(sound->stream);
    reply->stream = sound->id;
    reply->ring_handle = handle;
    reply->ring_bytes = bytes;
    return IA_OK;
}

int close(std::uint32_t id) {
    for (Sound** link = &gSounds; *link; link = &(*link)->next) {
        Sound* sound = *link;
        if (sound->id == id) {
            *link = sound->next;
            SDL_DestroyAudioStream(sound->stream);      // the audio thread is out of play() after this
            sound->ring->closed = 1;
            SDL_LockMutex(lock);
            region_release(sound->region);
            SDL_UnlockMutex(lock);
            SDL_free(sound);
            return IA_OK;
        }
    }
    return IA_ERR_INVALID;
}

int answer(const ia_request& request, ia_reply* reply) {
    switch (request.op) {
    case IA_OP_HELLO:
    case IA_OP_GET_STATE:
    case IA_OP_SET_LATENCY:     // the system's to choose
        return IA_OK;
    case IA_OP_OPEN:
        return open(request, reply);
    case IA_OP_CLOSE:
        return close(request.stream);
    case IA_OP_STREAM_VOLUME: {
        Sound* sound = find(request.stream);
        if (!sound) {
            return IA_ERR_INVALID;
        }
        const std::uint32_t volume = request.volume > 65536 ? 65536 : request.volume;
        sound->gain = request.mute ? 0.0f : static_cast<float>(volume) / 65536.0f;
        apply_gain(sound);
        return IA_OK;
    }
    case IA_OP_SET_MASTER:
        // This program's part of the system's mix; the system has a volume
        // of its own.
        gVolume = request.volume == IA_KEEP ? gVolume : request.volume > 100 ? 100 : request.volume;
        gMuted = request.mute == IA_KEEP ? gMuted : request.mute != 0;
        for (Sound* sound = gSounds; sound; sound = sound->next) {
            apply_gain(sound);
        }
        return IA_OK;
    case IA_OP_SET_DEVICE:
        return request.stream == IA_KEEP || request.stream == 0 ? IA_OK : IA_ERR_NO_DEVICE;
    default:
        return IA_ERR_INVALID;      // a loopback of the mix, too: it is not ours to hear
    }
}

}  // namespace

std::uint64_t audio_request(const std::IPCMessage* message, void* response, std::uint64_t capacity,
                            std::uint64_t* size) {
    ia_request request;
    ia_reply reply = {};
    if (!message || !response || message->size < sizeof(request) || capacity < sizeof(reply)) {
        return error(kInvalid);
    }
    SDL_memcpy(&request, message->data, sizeof(request));
    start();
    SDL_LockMutex(gLock);
    reply.status = request.version == IA_VERSION ? answer(request, &reply) : IA_ERR_INVALID;
    reply.master_volume = gVolume;
    reply.master_mute = gMuted ? 1 : 0;
    reply.device_rate = IA_DEVICE_RATE;
    reply.has_device = has_device() ? 1 : 0;
    for (const Sound* sound = gSounds; sound; sound = sound->next) {
        ++reply.streams;
    }
    reply.device_open = reply.streams > 0 ? 1 : 0;
    int frames = 0;
    SDL_AudioSpec spec = {};
    if (gHasAudio && SDL_GetAudioDeviceFormat(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, &frames) && spec.freq > 0) {
        reply.latency_frames = static_cast<std::uint32_t>(static_cast<std::int64_t>(frames) * IA_DEVICE_RATE / spec.freq);
    }
    reply.underruns = static_cast<std::uint32_t>(SDL_GetAtomicInt(&gUnderruns));
    reply.device = reply.has_device ? 0 : IA_KEEP;
    reply.device_auto = 1;
    SDL_UnlockMutex(gLock);
    SDL_memcpy(response, &reply, sizeof(reply));
    if (size) {
        *size = sizeof(reply);
    }
    return 0;
}

// The Audio call's Info: one device, whatever the system plays on.
std::uint64_t audio_device(std::uint64_t command, std::uint64_t index, void* info) {
    constexpr int kNoDevice = 19;
    if (command != 0) {
        return error(kPerm);    // the device itself is the system's
    }
    start();
    SDL_LockMutex(gLock);
    const bool there = index == 0 && has_device();
    SDL_UnlockMutex(gLock);
    if (!there) {
        return error(kNoDevice);
    }
    if (!info) {
        return error(kInvalid);
    }
    ia_device_info out = {};
    SDL_strlcpy(out.name, "host", sizeof(out.name));
    SDL_strlcpy(out.label, "System default", sizeof(out.label));
    out.rate = IA_DEVICE_RATE;
    out.channels = 2;
    out.bits = 16;
    out.present = 1;
    SDL_memcpy(info, &out, sizeof(out));
    return 0;
}

}  // namespace host
