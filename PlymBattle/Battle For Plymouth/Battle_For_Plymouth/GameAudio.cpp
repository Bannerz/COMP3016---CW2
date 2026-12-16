#include "GameAudio.h"

#include <SDL3/SDL.h>
#include <assimp/scene.h>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <memory>
#include <vector>

#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "mfplat.lib")
#pragma comment(lib, "mfreadwrite.lib")
#pragma comment(lib, "mfuuid.lib")

namespace {
using Microsoft::WRL::ComPtr;
constexpr DWORD audioStream = MF_SOURCE_READER_FIRST_AUDIO_STREAM;

HRESULT openTrack(const wchar_t* path, ComPtr<IMFSourceReader>& reader, SDL_AudioSpec& format)
{
    HRESULT result = MFCreateSourceReaderFromURL(path, nullptr, reader.ReleaseAndGetAddressOf());
    if (FAILED(result)) return result;
    ComPtr<IMFMediaType> type;
    if (FAILED(result = MFCreateMediaType(type.GetAddressOf())) ||
        FAILED(result = type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio)) ||
        FAILED(result = type->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM)) ||
        FAILED(result = reader->SetCurrentMediaType(audioStream, nullptr, type.Get())) ||
        FAILED(result = reader->GetCurrentMediaType(audioStream, type.ReleaseAndGetAddressOf())))
        return result;

    UINT32 channels = 0, rate = 0, bits = 0;
    if (FAILED(type->GetUINT32(MF_MT_AUDIO_NUM_CHANNELS, &channels)) ||
        FAILED(type->GetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, &rate)) ||
        FAILED(type->GetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, &bits)) ||
        bits != 16 || channels < 1 || channels > 8 || rate < 8000 || rate > 192000)
        return MF_E_INVALIDMEDIATYPE;
    format = {SDL_AUDIO_S16, int(channels), int(rate)};
    return S_OK;
}

bool queueSample(SDL_AudioStream* stream, IMFSample* sample)
{
    ComPtr<IMFMediaBuffer> buffer;
    if (FAILED(sample->ConvertToContiguousBuffer(buffer.GetAddressOf()))) return false;
    BYTE* data = nullptr;
    DWORD length = 0;
    if (FAILED(buffer->Lock(&data, nullptr, &length))) return false;
    const bool queued = length == 0 || SDL_PutAudioStreamData(stream, data, int(length));
    buffer->Unlock();
    return queued;
}

float randomUnit()
{
    static thread_local Uint64 state = SDL_GetPerformanceCounter();
    return SDL_randf_r(&state);
}

// Decode once on the music thread. Each effect has its own SDL stream so the
// music crossfade, individual impacts and three local ambiences can overlap.
struct Effect {
    std::unique_ptr<SDL_AudioStream, decltype(&SDL_DestroyAudioStream)> stream{nullptr, SDL_DestroyAudioStream};
    decltype(stream) alternate{nullptr, SDL_DestroyAudioStream};
    std::vector<Sint16> pcm;
    float gain = 0.f;

    bool load(SDL_AudioDeviceID device, const wchar_t* file, bool loop, bool indoor=false)
    {
        ComPtr<IMFSourceReader> reader;
        SDL_AudioSpec spec{};
        if (FAILED(openTrack(file, reader, spec)) || spec.channels > 2) return false;
        for (;;) {
            ComPtr<IMFSample> sample;
            DWORD flags = 0;
            if (FAILED(reader->ReadSample(audioStream, 0, nullptr, &flags, nullptr, sample.GetAddressOf())) ||
                (flags & (MF_SOURCE_READERF_ERROR | MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED))) return false;
            if (sample) {
                ComPtr<IMFMediaBuffer> buffer;
                if (FAILED(sample->ConvertToContiguousBuffer(buffer.GetAddressOf()))) return false;
                BYTE* bytes = nullptr;
                DWORD length = 0;
                if (FAILED(buffer->Lock(&bytes, nullptr, &length))) return false;
                const auto* data = reinterpret_cast<const Sint16*>(bytes);
                const auto count = length / sizeof(Sint16);
                if (spec.channels == 1) pcm.insert(pcm.end(), data, data + count);
                else for (std::size_t i = 1; i < count; i += 2)
                    pcm.push_back(Sint16((int(data[i-1]) + data[i]) / 2));
                buffer->Unlock();
                if (pcm.size() > 90u * spec.freq) return false;
            }
            if (flags & MF_SOURCE_READERF_ENDOFSTREAM) break;
        }
        spec.channels = 1;
        if (pcm.empty()) return false;
        if (loop) {
            // Overlap the ends with an equal-power fade, including MP3 padding.
            const int overlap = spec.freq / 2;
            if (pcm.size() < 3u * overlap) return false;
            for (int i = 0; i < overlap; ++i) {
                const float angle = 1.57079633f * i / overlap;
                auto& end = pcm[pcm.size() - overlap + i];
                end = Sint16(std::clamp(end * std::cos(angle) + pcm[i] * std::sin(angle), -32767.f, 32767.f));
            }
            pcm.erase(pcm.begin(), pcm.begin() + overlap);
        } else {
            const auto first = std::find_if(pcm.begin(), pcm.end(), [](int v) { return std::abs(v) > 120; });
            pcm.erase(pcm.begin(), first);
            if (pcm.empty()) return false;
        }
        if (indoor) {
            // A short early reflection on indoor steps, mixed once during loading.
            const auto delay=std::size_t(spec.freq*.043);
            const auto count=pcm.size();
            pcm.resize(count+delay);
            for (auto i=count;i-->0;) pcm[i+delay]=Sint16(std::clamp(
                pcm[i+delay]+.15f*pcm[i],-32767.f,32767.f));
        }
        stream.reset(SDL_CreateAudioStream(&spec, nullptr));
        if (stream && SDL_BindAudioStream(device, stream.get())) {
            if (!loop) {
                // Let the previous foot's tail ring out while sprinting.
                alternate.reset(SDL_CreateAudioStream(&spec, nullptr));
                if (alternate && !SDL_BindAudioStream(device, alternate.get())) alternate.reset();
            }
            return true;
        }
        stream.reset();
        return false;
    }

    void play(float level, float pitch)
    {
        if (!stream) return;
        SDL_ClearAudioStream(stream.get());
        SDL_SetAudioStreamFrequencyRatio(stream.get(), pitch);
        SDL_SetAudioStreamGain(stream.get(), level);
        SDL_PutAudioStreamData(stream.get(), pcm.data(), int(pcm.size() * sizeof(Sint16)));
        SDL_FlushAudioStream(stream.get());
        if (alternate) stream.swap(alternate);
    }

    void ambience(float target, float master, float blend)
    {
        if (!stream) return;
        gain += (target - gain) * blend;
        if (gain < .0001f && target == 0.f) {
            if (gain > 0.f) SDL_ClearAudioStream(stream.get());
            gain = 0.f;
            return;
        }
        if (SDL_GetAudioStreamQueued(stream.get()) == 0)
            SDL_SetAudioStreamFrequencyRatio(stream.get(), .975f + .05f * randomUnit());
        SDL_SetAudioStreamGain(stream.get(), gain * master);
        const int bytes = int(pcm.size() * sizeof(Sint16));
        if (SDL_GetAudioStreamQueued(stream.get()) < bytes / 8)
            SDL_PutAudioStreamData(stream.get(), pcm.data(), bytes);
    }
};

struct MusicVoice {
    std::unique_ptr<SDL_AudioStream, decltype(&SDL_DestroyAudioStream)> stream{nullptr, SDL_DestroyAudioStream};
    ComPtr<IMFSourceReader> reader;
    int queueLimit = 0;
    bool ended = false;
    float weight = 0.0f;
    float startWeight = 0.0f;

    bool open(SDL_AudioDeviceID device, const wchar_t* path)
    {
        SDL_AudioSpec format{};
        const HRESULT result = openTrack(path, reader, format);
        if (FAILED(result)) {
            std::fprintf(stderr, "Could not decode %ls: 0x%08lX\n", path, static_cast<unsigned long>(result));
            clear();
            return false;
        }
        stream.reset(SDL_CreateAudioStream(&format, nullptr));
        if (!stream || !SDL_SetAudioStreamGain(stream.get(), 0) || !SDL_BindAudioStream(device, stream.get())) {
            std::fprintf(stderr, "Could not start music playback: %s\n", SDL_GetError());
            clear();
            return false;
        }
        queueLimit = format.freq * format.channels * int(sizeof(Sint16)) / 2;
        std::printf("Music: %ls\n", path);
        return true;
    }

    void clear()
    {
        stream.reset();
        reader.Reset();
        ended = false;
        weight = startWeight = 0.0f;
    }

    void fill(bool loop)
    {
        while (reader && SDL_GetAudioStreamQueued(stream.get()) < queueLimit) {
            ComPtr<IMFSample> sample;
            DWORD flags = 0;
            const HRESULT result = reader->ReadSample(audioStream, 0, nullptr, &flags, nullptr, sample.GetAddressOf());
            if (FAILED(result) || (flags & MF_SOURCE_READERF_ERROR) ||
                (sample && !queueSample(stream.get(), sample.Get()))) {
                std::fprintf(stderr, "Music playback stopped while reading audio.\n");
                ended = true;
                reader.Reset();
                break;
            }
            if (flags & MF_SOURCE_READERF_ENDOFSTREAM) {
                PROPVARIANT beginning{};
                beginning.vt = VT_I8;
                if (!loop || FAILED(reader->SetCurrentPosition(GUID_NULL, beginning))) {
                    SDL_FlushAudioStream(stream.get());
                    ended = true;
                    reader.Reset();
                }
                break;
            }
        }
    }
};
}

void ChurchAudioZone::locate(const aiScene& scene)
{
    found = false;
    const aiNode* floor = scene.mRootNode
        ? scene.mRootNode->FindNode("St Andrew | supplied Minster | Sanctuary steps and aisle flagstones")
        : nullptr;
    if (!floor) return;
    aiMatrix4x4 world = floor->mTransformation;
    for (const aiNode* parent = floor->mParent; parent; parent = parent->mParent)
        world = parent->mTransformation * world;
    toChurch = world.Inverse();
    found = true;
}

bool ChurchAudioZone::contains(float x, float feetY, float z) const
{
    if (!found) return false;
    const aiVector3D p = toChurch * aiVector3D(x, feetY, z);
    if (p.y < -0.20f || p.y > 3.4f) return false;
    // Local glTF coordinates measured just inside the nave, tower entrance and side chapel walls.
    return (p.x > -13.9f && p.x < 9.0f && p.z > -17.5f && p.z < 25.0f)
        || (p.x > -5.65f && p.x < 0.75f && p.z > -25.5f && p.z < -17.35f)
        || (p.x > 8.75f && p.x < 14.28f && p.z > 11.7f && p.z < 21.9f);
}

GameAudio::~GameAudio()
{
    stop();
}

void GameAudio::start()
{
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        std::fprintf(stderr, "Music unavailable: %s\n", SDL_GetError());
        return;
    }
    worker = std::thread(&GameAudio::streamMusic, this);
}

void GameAudio::stop()
{
    stopping.store(true);
    if (worker.joinable()) worker.join();
}

void GameAudio::update(bool title, bool insideChurch, bool inBattle)
{
    if (title) {
        surroundings(0, 0, 0);
        impact.store(0);
        churchCue = false;
        requested.store(Track::Menu);
        return;
    }
    if (!insideChurch || inBattle) churchCue = false;
    else if (!insideLastFrame) churchCue = true;
    insideLastFrame = insideChurch;
    requested.store(inBattle ? Track::Battle : churchCue ? Track::Church : Track::Exploration);
}

void GameAudio::streamMusic()
{
    const HRESULT apartment = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (FAILED(apartment)) {
        std::fprintf(stderr, "Music decoder could not start: 0x%08lX\n", static_cast<unsigned long>(apartment));
        return;
    }
    const HRESULT startup = MFStartup(MF_VERSION);
    if (FAILED(startup)) {
        std::fprintf(stderr, "Media Foundation could not start: 0x%08lX\n", static_cast<unsigned long>(startup));
        CoUninitialize();
        return;
    }

    const wchar_t* paths[] = {nullptr, L"assets/audio/music/Stone-Hall Resonance 1.mp3",
        L"assets/audio/music/Stone-Hall Resonance 2.mp3", L"assets/audio/music/Aah.mp3",
        L"assets/audio/music/The Charge at Dawn.mp3"};
    std::array<MusicVoice, sizeof(paths) / sizeof(paths[0])> voices;
    const auto index = [](Track track) { return static_cast<std::size_t>(track); };
    const auto church = index(Track::Church);
    const auto device = SDL_OpenAudioDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, nullptr);
    if (!device) std::fprintf(stderr, "Could not open music playback: %s\n", SDL_GetError());

    const wchar_t* clips[] = {
        L"assets/audio/sound effects/freesound_community-footsteps-dirt-gravel-6823.mp3",
        L"assets/audio/sound effects/freesound_community-footsteps-gravel-st-77200.mp3",
        L"assets/audio/sound effects/freesound_community-concrete-footsteps-1-6265.mp3",
        L"assets/audio/sound effects/dragon-studio-footsteps-on-wood-397989.mp3",
        L"assets/audio/sound effects/freesound_community-indoor-footsteps-6385.mp3",
        L"assets/audio/sound effects/river_gush.mp3",
        L"assets/audio/sound effects/soundreality-fire-sound-334130.mp3",
        L"assets/audio/sound effects/dragon-studio-ocean-waves-376898.mp3"
    };
    std::array<Effect, 8> effects;
    for (unsigned i = 0; device && i < effects.size() && !stopping.load(); ++i)
        if (!effects[i].load(device, clips[i], i >= 5,i==unsigned(StepSurface::Indoor)))
            std::fprintf(stderr, "Could not load sound effect %ls\n", clips[i]);
    Uint64 lastMix = SDL_GetTicks();
    Track selected = Track::Silence;
    Track previousRequest = Track::Silence;
    Track failed = Track::Silence;
    bool churchEnded = false;
    Uint64 fadeStart = 0;
    float fadeDurationMs = 1100.0f;
    constexpr float baseVolume = 0.36f;

    while (device && !stopping.load()) {
        const Track next = requested.load();
        const auto now = SDL_GetTicks();
        const float blend = 1.f - std::exp(-float(now - lastMix) / 240.f);
        lastMix = now;
        const float master = effectsVolume();
        effects[5].ambience(.35f * river.load(), master, blend);
        effects[6].ambience(.40f * hearth.load(), master, blend);
        effects[7].ambience(.32f * sea.load(), master, blend);
        const int hit = impact.exchange(0) - 1;
        if (hit >= 0 && (hit & 7) < 5 && master > 0.f && next != Track::Menu) {
            const float strength = hit & 8 ? .18f : hit & 16 ? .56f : .43f;
            const float pitch = .92f + .15f * randomUnit() + (hit & 16 ? .04f : 0.f);
            effects[hit & 7].play(master * strength * (.94f + .12f * randomUnit()), pitch);
        }
        if (next != previousRequest) {
            churchEnded = false;
            failed = Track::Silence;
        }
        previousRequest = next;
        for (std::size_t i = 1; i < voices.size(); ++i)
            voices[i].fill(i != church);
        if (next == Track::Church && voices[church].ended) churchEnded = true;

        Track target = churchEnded ? Track::Exploration : next;
        if (target != selected && (target == Track::Silence || target != failed)) {
            const auto incoming = index(target);
            if (incoming && !voices[incoming].stream) {
                if (voices[incoming].open(device, paths[incoming])) voices[incoming].fill(incoming != church);
                if (!voices[incoming].stream || SDL_GetAudioStreamQueued(voices[incoming].stream.get()) <= 0) {
                    voices[incoming].clear();
                    failed = target;
                    if (selected == Track::Church) target = Track::Silence;
                }
            }
            if (target == Track::Silence || target != failed) {
                // Retarget from the weights already heard, including when a fade reverses.
                for (auto& voice : voices) voice.startWeight = voice.weight;
                fadeDurationMs = selected == Track::Church || voices[church].weight > 0.0f ? 400.0f : 1100.0f;
                selected = target;
                fadeStart = SDL_GetTicks();
            }
        }
        const float t = std::min(1.0f, float(SDL_GetTicks() - fadeStart) / fadeDurationMs);
        const float eased = t * t * (3.0f - 2.0f * t);
        const float volume = baseVolume * musicGain.load();
        for (std::size_t i = 1; i < voices.size(); ++i) {
            auto& voice = voices[i];
            if (!voice.stream) continue;
            const bool active = i == index(selected);
            if (!active && t >= 1.0f) {
                voice.clear();
                continue;
            }
            voice.weight = (1.0f - eased) * voice.startWeight + (active ? eased : 0.0f);
            // Interpolating power keeps the midpoint from dipping between two tracks.
            SDL_SetAudioStreamGain(voice.stream.get(), volume * std::sqrt(voice.weight));
        }
        SDL_Delay(10);
    }
    for (auto& voice : voices) voice.clear();
    for (auto& effect : effects) { effect.stream.reset(); effect.alternate.reset(); }
    if (device) SDL_CloseAudioDevice(device);
    MFShutdown();
    CoUninitialize();
}
