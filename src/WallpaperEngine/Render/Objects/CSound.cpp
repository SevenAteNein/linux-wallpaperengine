#include <SDL.h>

#include <algorithm>
#include <ranges>

#include "CSound.h"

#include "WallpaperEngine/FileSystem/Container.h"

using namespace WallpaperEngine::Render::Objects;

CSound::CSound (Wallpapers::CScene& scene, const Sound& sound) :
    CObject (scene, sound), ScriptableObject (scene, sound), m_sound (sound) {
    this->registerProperty ("volume", *sound.volume->value);

    if (!sound.startsilent) {
	this->play ();
    }
}

CSound::~CSound () { this->stop (); }

void CSound::play () {
    if (this->isPaused ()) {
	for (const auto& stream : this->m_audioStreams | std::views::values) {
	    stream->setPaused (false);
	}

	return;
    }

    this->stop ();

    if (this->getContext ().getApp ().getContext ().settings.audio.enabled) {
	this->load ();
    }
}

void CSound::pause () {
    for (const auto& stream : this->m_audioStreams | std::views::values) {
	// there's nothing to resume in these
	if (!stream->isFinished ()) {
	    stream->setPaused (true);
	}
    }
}

void CSound::stop () {
    // free all the sound buffers and streams
    for (const auto& stream : this->m_audioStreams) {
	this->getScene ().getAudioContext ().removeStream (stream.first);
	delete stream.second;
    }

    this->m_audioStreams.clear ();
}

void CSound::load () {
    for (const auto& cur : this->m_sound.sounds) {
	auto stream
	    = new Audio::AudioStream (this->getScene ().getAudioContext (), this->getAssetLocator ().read (cur));

	stream->setRepeat (this->m_sound.playbackmode.has_value () && this->m_sound.playbackmode == "loop");

	stream->setVolume (this->m_sound.volume->value->getFloat ());

	// add the stream to the context so it can be played
	this->m_audioStreams.insert_or_assign (this->getScene ().getAudioContext ().addStream (stream), stream);
    }
}

bool CSound::isPlaying () const {
    return std::ranges::any_of (this->m_audioStreams, [] (const auto& stream) {
	return !stream.second->isFinished () && !stream.second->isPaused ();
    });
}

bool CSound::isPaused () const {
    return std::ranges::any_of (this->m_audioStreams, [] (const auto& stream) { return stream.second->isPaused (); });
}

void CSound::render () {
    for (const auto& stream : this->m_audioStreams) {
	stream.second->setVolume (this->m_sound.volume->value->getFloat ());
    }
}
