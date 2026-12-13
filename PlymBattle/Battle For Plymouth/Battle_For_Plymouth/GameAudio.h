#pragma once

#include <assimp/matrix4x4.h>
#include <atomic>
#include <thread>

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
    void update(bool title, bool insideChurch = false, bool inBattle = false);
};
