#include <gtest/gtest.h>

#include <cmath>
#include <vector>

#include "pixel_engine/audio/audio.h"

using namespace pixel_engine;

namespace
{
	std::shared_ptr<PESound> Sine(float seconds, float freq = 440.0f, float amp = 0.5f)
	{
		auto s = std::make_shared<PESound>();
		s->sampleRate = PEAudio::kRate; s->channels = 1;
		s->samples.resize(static_cast<size_t>(seconds * s->sampleRate));
		for (size_t i = 0; i < s->samples.size(); ++i)
			s->samples[i] = amp * std::sin(6.2831853f * freq * i / s->sampleRate);
		return s;
	}

	float Peak(const std::vector<float>& v) { float p = 0; for (float x : v) p = std::max(p, std::fabs(x)); return p; }
}

// mixer works without init

TEST(Audio, SilenceWhenNothingPlays)
{
	PEAudio a;
	std::vector<float> out(960);
	a.Mix(out.data(), 480);
	EXPECT_EQ(Peak(out), 0.0f);
}

TEST(Audio, OneShotPlaysThenFrees)
{
	PEAudio a;
	auto h = a.Play(Sine(0.05f));
	ASSERT_TRUE(h.Valid());
	std::vector<float> out(960);
	a.Mix(out.data(), 480);
	EXPECT_GT(Peak(out), 0.3f);
	for (int i = 0; i < 10; ++i) a.Mix(out.data(), 480); // outlasts short sound
	EXPECT_FALSE(a.IsPlaying(h));
	EXPECT_EQ(a.ActiveVoices(), 0u);
}

TEST(Audio, LoopKeepsPlaying)
{
	PEAudio a;
	PEPlayParams p; p.loop = true; p.bus = PEBus::Music;
	auto h = a.Play(Sine(0.02f), p);
	std::vector<float> out(960);
	for (int i = 0; i < 50; ++i) a.Mix(out.data(), 480);
	EXPECT_TRUE(a.IsPlaying(h));
	EXPECT_GT(Peak(out), 0.3f);
}

TEST(Audio, FadeOutStopsTheVoice)
{
	PEAudio a;
	PEPlayParams p; p.loop = true;
	auto h = a.Play(Sine(1.0f), p);
	a.Stop(h, 0.05f);
	std::vector<float> out(960);
	for (int i = 0; i < 8; ++i) a.Mix(out.data(), 480);
	EXPECT_FALSE(a.IsPlaying(h));
}

TEST(Audio, BusVolumeScalesOutput)
{
	PEAudio a;
	a.SetBusVolume(PEBus::Sfx, 0.0f);
	a.Play(Sine(0.5f));
	std::vector<float> out(960);
	a.Mix(out.data(), 480);
	EXPECT_EQ(Peak(out), 0.0f);
}

TEST(Audio, StaleHandleDoesNotStopANewSound)
{
	PEAudio a;
	auto first = a.Play(Sine(0.01f));
	std::vector<float> out(960);
	for (int i = 0; i < 3; ++i) a.Mix(out.data(), 480); // first sound frees slot
	auto second = a.Play(Sine(1.0f));
	EXPECT_EQ(first.index, second.index); // same slot reused
	a.Stop(first); // stale handle ignored
	EXPECT_TRUE(a.IsPlaying(second));
}

TEST(Audio, PitchChangesPlaybackLength)
{
	PEAudio a;
	PEPlayParams p; p.pitch = 2.0f;
	auto h = a.Play(Sine(0.1f), p); // double speed halves length
	std::vector<float> out(960);
	for (int i = 0; i < 6; ++i) a.Mix(out.data(), 480);
	EXPECT_FALSE(a.IsPlaying(h));
}

TEST(Audio, ManyLoudVoicesStayInRange)
{
	PEAudio a;
	for (int i = 0; i < 40; ++i) a.Play(Sine(0.5f, 200.0f + i, 0.9f));
	std::vector<float> out(960);
	a.Mix(out.data(), 480);
	EXPECT_LE(Peak(out), 1.0f);
}

#ifdef VN_ASSET_DIR
TEST(AudioAssets, GameMusicAndEffectsDecode)
{
	const std::string root = std::string(VN_ASSET_DIR) + "/audio/";
	for (const char* track : { "title", "forest", "boss" })
	{
		auto s = PESound::Load(root + "music/" + track + ".ogg");
		ASSERT_NE(s, nullptr) << track;
		EXPECT_GT(s->Frames(), s->sampleRate * 5u) << track; // at least five seconds
		EXPECT_GT(s->loopEnd, s->loopStart) << track << " has no loop points";
	}
	for (const char* sfx : { "sfx/hit/hit_0.ogg", "sfx/dash/dash_0.ogg", "sfx/ui_confirm/ui_confirm_0.ogg" })
	{
		auto s = PESound::Load(root + sfx);
		ASSERT_NE(s, nullptr) << sfx;
		EXPECT_GT(s->Frames(), 100u);
	}
}
#endif
