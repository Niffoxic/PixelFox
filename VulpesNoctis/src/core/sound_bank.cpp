// vulpes noctis mit license
#include "sound_bank.h"

#include <algorithm>
#include <cmath>

namespace fs = std::filesystem;

namespace
{
	constexpr const char* kSfxFolders[] = { "hit", "hurt", "dash", "spell", "death", "pickup", "step", "ui_move", "ui_confirm", "slam" };
	constexpr const char* kMusicFiles[] = { "", "title", "forest", "boss" };
}

void vn::SoundBank::Load(pixel_engine::PEAudio& audio, const fs::path& root)
{
	m_pAudio = &audio;
	std::error_code ec;
	for (size_t i = 0; i < std::size(kSfxFolders); ++i)
	{
		const fs::path dir = root / "sfx" / kSfxFolders[i];
		std::vector<fs::path> files;
		for (const auto& e : fs::directory_iterator(dir, ec))
		{
			const auto ext = e.path().extension().string();
			if (ext == ".ogg" || ext == ".wav") files.push_back(e.path());
		}
		std::sort(files.begin(), files.end());
		for (const auto& f : files)
			if (auto s = pixel_engine::PESound::Load(f.string())) m_sfx[i].push_back(std::move(s));
	}
	for (size_t i = 1; i < std::size(kMusicFiles); ++i)
		m_music[i] = pixel_engine::PESound::Load((root / "music" / (std::string(kMusicFiles[i]) + ".ogg")).string());
}

void vn::SoundBank::Play(Sfx sfx, float volume, float x)
{
	if (!m_pAudio) return;
	const auto& variants = m_sfx[static_cast<size_t>(sfx)];
	if (variants.empty()) return;

	pixel_engine::PEPlayParams p{};
	p.volume = volume;
	p.pitch  = std::uniform_real_distribution<float>(0.94f, 1.06f)(m_rng);
	p.bus    = (sfx == Sfx::UiMove || sfx == Sfx::UiConfirm) ? pixel_engine::PEBus::Ui : pixel_engine::PEBus::Sfx;
	if (!std::isnan(x)) p.pan = std::clamp((x - m_fListenerX) / 320.0f, -0.8f, 0.8f);
	m_pAudio->Play(variants[std::uniform_int_distribution<size_t>(0, variants.size() - 1)(m_rng)], p);
}

void vn::SoundBank::PlayMusic(Music track, float fade)
{
	if (!m_pAudio || track == m_current) return;
	m_pAudio->Stop(m_musicVoice, fade);
	m_current = track;
	m_musicVoice = {};
	const auto& s = m_music[static_cast<size_t>(track)];
	if (!s) return;
	pixel_engine::PEPlayParams p{};
	p.bus = pixel_engine::PEBus::Music; p.loop = true; p.fadeIn = fade; p.volume = 0.55f;
	m_musicVoice = m_pAudio->Play(s, p);
}
