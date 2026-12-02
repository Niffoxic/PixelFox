// vulpes noctis mit license
#pragma once

#include <array>
#include <filesystem>
#include <memory>
#include <random>
#include <vector>

#include "pixel_engine/audio/audio.h"

namespace vn
{
	enum class Sfx : uint8_t { Hit, Hurt, Dash, Spell, Death, Pickup, Step, UiMove, UiConfirm, Slam, Count };
	enum class Music : uint8_t { None, Title, Forest, Boss, Count };

	// sound effects and music
	class SoundBank final
	{
	public:
		void Load(pixel_engine::PEAudio& audio, const std::filesystem::path& root);

		// x pans relative to listener
		void Play(Sfx sfx, float volume = 1.0f, float x = std::numeric_limits<float>::quiet_NaN());
		void PlayMusic(Music track, float fade = 1.5f);
		void SetListener(float x) { m_fListenerX = x; }

	private:
		pixel_engine::PEAudio* m_pAudio{ nullptr };
		std::array<std::vector<std::shared_ptr<pixel_engine::PESound>>, static_cast<size_t>(Sfx::Count)> m_sfx;
		std::array<std::shared_ptr<pixel_engine::PESound>, static_cast<size_t>(Music::Count)> m_music;
		Music m_current{ Music::None };
		pixel_engine::PEVoiceHandle m_musicVoice{};
		float m_fListenerX{ 0 };
		std::mt19937 m_rng{ 99 };
	};
} // namespace vn
