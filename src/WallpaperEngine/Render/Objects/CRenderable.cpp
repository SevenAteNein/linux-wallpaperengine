#include "CRenderable.h"

#include <algorithm>
#include <cmath>

#include "WallpaperEngine/Data/Model/Material.h"
#include "WallpaperEngine/Data/Model/Object.h"
#include "WallpaperEngine/Data/Parsers/MaterialParser.h"

using namespace WallpaperEngine;
using namespace WallpaperEngine::Render::Objects;
using namespace WallpaperEngine::Render::Objects::Effects;
using namespace WallpaperEngine::Data::Parsers;
using namespace WallpaperEngine::Data::Builders;

CRenderable::CRenderable (Wallpapers::CScene& scene, const Object& object, const Material& material) :
    CObject (scene, object), Render::FBOProvider (&scene), m_material (material) { }

void CRenderable::detectTexture () {
    if (TextureMap* textures = &(*this->m_material.passes.begin ())->textures; !textures->empty ()) {
	std::string textureName = textures->begin ()->second;

	if (textureName.find ("_rt_") == 0 || textureName.find ("_alias_") == 0) {
	    this->m_texture = this->getScene ().findFBO (textureName);
	} else {
	    this->m_texture = this->getContext ().resolveTexture (textureName);
	}
    }
}

void CRenderable::setup () {
    CObject::setup ();

    // calculate full animation time (if any)
    this->m_animationTime = 0.0f;

    for (const auto& cur : this->getTexture ()->getFrames ()) {
	this->m_animationTime += cur->frametime;
    }
}

std::shared_ptr<const TextureProvider> CRenderable::getTexture () const { return this->m_texture; }

double CRenderable::getAnimationTime () const { return this->m_animationTime; }

double CRenderable::getAnimationPosition () const {
    if (this->m_animationTime <= 0.0) {
	return 0.0;
    }

    const double position = this->m_animationPausedAt.value_or (
	this->getContext ().getDriver ().getRenderTime () * this->m_animationRate + this->m_animationOffset
    );
    const double wrapped = std::fmod (position, this->m_animationTime);

    return wrapped < 0.0 ? wrapped + this->m_animationTime : wrapped;
}

int CRenderable::getAnimationFrame () const {
    double position = this->getAnimationPosition ();
    int index = 0;

    for (const auto& cur : this->getTexture ()->getFrames ()) {
	position -= cur->frametime;

	if (position <= 0.0) {
	    return index;
	}

	index++;
    }

    return std::max (0, index - 1);
}

bool CRenderable::isAnimationPlaying () const { return !this->m_animationPausedAt.has_value (); }

double CRenderable::getAnimationRate () const { return this->m_animationRate; }

void CRenderable::setAnimationFrame (int frame) {
    const auto& frames = this->getTexture ()->getFrames ();

    if (frames.empty ()) {
	return;
    }

    frame = std::clamp (frame, 0, static_cast<int> (frames.size ()) - 1);

    // aim for the middle of the frame so rounding never picks one of its neighbours
    double position = frames[frame]->frametime / 2.0;

    for (int i = 0; i < frame; i++) {
	position += frames[i]->frametime;
    }

    if (this->m_animationPausedAt.has_value ()) {
	this->m_animationPausedAt = position;
    } else {
	this->m_animationOffset = position - this->getContext ().getDriver ().getRenderTime () * this->m_animationRate;
    }
}

void CRenderable::setAnimationRate (double rate) {
    const double position = this->getAnimationPosition ();

    this->m_animationRate = rate;

    if (!this->m_animationPausedAt.has_value ()) {
	this->m_animationOffset = position - this->getContext ().getDriver ().getRenderTime () * rate;
    }
}

void CRenderable::playAnimation () {
    if (!this->m_animationPausedAt.has_value ()) {
	return;
    }

    this->m_animationOffset
	= *this->m_animationPausedAt - this->getContext ().getDriver ().getRenderTime () * this->m_animationRate;
    this->m_animationPausedAt = std::nullopt;
}

void CRenderable::pauseAnimation () {
    if (!this->m_animationPausedAt.has_value ()) {
	this->m_animationPausedAt = this->getAnimationPosition ();
    }
}
