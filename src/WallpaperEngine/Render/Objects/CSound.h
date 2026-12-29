#pragma once

#include "WallpaperEngine/Audio/AudioStream.h"
#include "WallpaperEngine/Render/CObject.h"
#include "WallpaperEngine/Scripting/ScriptableObject.h"

using namespace WallpaperEngine;

namespace WallpaperEngine::Render::Wallpapers {
class CScene;
}

namespace WallpaperEngine::Render::Objects {
using namespace WallpaperEngine::Data::Model;

class CSound final : public Scripting::ScriptableObject {
public:
    CSound (Wallpapers::CScene& scene, const Sound& sound);
    ~CSound () override;

    void render () override;

    /** Resumes the sound if it was paused, starts playing it from the beginning otherwise */
    void play ();
    /** Pauses the sound, keeping its position */
    void pause ();
    /** Stops the sound, freeing everything used for playback */
    void stop ();
    [[nodiscard]] bool isPlaying () const;
    [[nodiscard]] bool isPaused () const;

protected:
    void load ();

private:
    std::map<int, Audio::AudioStream*> m_audioStreams = {};

    const Sound& m_sound;
};
} // namespace WallpaperEngine::Render::Objects
