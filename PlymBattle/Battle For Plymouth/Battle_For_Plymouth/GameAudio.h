#pragma once

#include <assimp/matrix4x4.h>
#include <atomic>
#include <thread>
#include "SoundEffects.h"

struct aiScene;

class ChurchAudioZone {
    aiMatrix4x4 toChurch;
    bool found = false;

public:
    void locate(const aiScene& scene);
    const aiMatrix4x4* worldToLocal() const { return found ? &toChurch : nullptr; }
    bool contains(float x, float feetY, float z) const;
};

class GameAudio {
    enum class Track { Silence, Menu, Exploration, Church, Battle };
    std::atomic<Track> requested{Track::Silence};
    std::atomic<bool> stopping{false};
    std::atomic<float> musicGain{1.0f};
    std::atomic<float> effectsGain{1.f}, river{0.f}, hearth{0.f}, sea{0.f};
    std::atomic<int> impact{0};
    std::thread worker;
    bool insideLastFrame = false;
    bool churchCue = false;

    void streamMusic();

public:
    ~GameAudio();
    void start();
    void stop();
    float volume() const { return musicGain.load(); }
    void setMusicGain(float gain) { musicGain.store(gain); }
    float effectsVolume() const { return effectsGain.load(); }
    void setEffectsGain(float gain) { effectsGain.store(gain); }
    void step(StepSurface surface, bool crouching, bool running) {
        impact.store(1 + int(surface) + (crouching ? 8 : running ? 16 : 0));
    }
    void surroundings(float water, float fire, float coast) {
        river.store(water);
        hearth.store(fire);
        sea.store(coast);
    }
    void update(bool title, bool insideChurch = false, bool inBattle = false);
};
