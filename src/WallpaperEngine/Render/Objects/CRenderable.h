#pragma once
#include <optional>

#include "WallpaperEngine/Render/CObject.h"
#include "WallpaperEngine/Render/FBOProvider.h"
#include "WallpaperEngine/Render/Objects/Effects/CPass.h"
#include "WallpaperEngine/Render/Wallpapers/CScene.h"

#include "WallpaperEngine/Render/Shaders/Shader.h"

using namespace WallpaperEngine;
using namespace WallpaperEngine::Render;

namespace WallpaperEngine::Render::Objects {
class CRenderable : virtual public CObject, public FBOProvider {
    friend CObject;

public:
    CRenderable (Wallpapers::CScene& scene, const Object& object, const Material& material);

    [[nodiscard]] std::shared_ptr<const TextureProvider> getTexture () const;

    [[nodiscard]] double getAnimationTime () const;

    /**
     * @return The point (in seconds) the texture's animation is at
     */
    [[nodiscard]] double getAnimationPosition () const;
    /**
     * @return The frame of the texture's animation being displayed
     */
    [[nodiscard]] int getAnimationFrame () const;
    [[nodiscard]] bool isAnimationPlaying () const;
    [[nodiscard]] double getAnimationRate () const;
    void setAnimationFrame (int frame);
    void setAnimationRate (double rate);
    void playAnimation ();
    void pauseAnimation ();

    void setup () override;

    [[nodiscard]] virtual const float& getBrightness () const = 0;
    [[nodiscard]] virtual const float& getUserAlpha () const = 0;
    [[nodiscard]] virtual const float& getAlpha () const = 0;
    [[nodiscard]] virtual const glm::vec3& getColor () const = 0;
    [[nodiscard]] virtual const glm::vec4& getColor4 () const = 0;
    [[nodiscard]] virtual const glm::vec3& getCompositeColor () const = 0;

protected:
    void detectTexture ();

    double m_animationTime = 0.0;
    /** Playback speed */
    double m_animationRate = 1.0;
    /** Added to the render time to get the animation's position */
    double m_animationOffset = 0.0;
    /** Position the animation is paused at, if it is */
    std::optional<double> m_animationPausedAt = std::nullopt;

    std::shared_ptr<const TextureProvider> m_texture = nullptr;
    const Material& m_material;
};
}
