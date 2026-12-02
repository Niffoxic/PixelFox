#include <gtest/gtest.h>

#include <memory>
#include <random>
#include <vector>

#include "pixel_engine/gfx/draw_list.h"
#include "pixel_engine/gfx/simd.h"
#include "pixel_engine/gfx/soft_renderer.h"
#include "pixel_engine/jobs/job_system.h"

using namespace pixel_engine;

namespace
{
	constexpr int W = 320, H = 180;

	// busy random test scene
	struct Scene
	{
		std::unique_ptr<PEImage> sprite;
		std::vector<uint8_t> cells;
		PEDrawList list;

		Scene()
		{
			sprite = std::make_unique<PEImage>(16, 16);
			std::mt19937 rng(42);
			for (int y = 0; y < 16; ++y)
				for (int x = 0; x < 16; ++x)
				{
					const uint32_t a = ((x - 8) * (x - 8) + (y - 8) * (y - 8) < 50) ? 255u : (rng() % 3 == 0 ? 128u : 0u);
					sprite->Row(y)[x] = PackRGBA((rng() % 256) * a / 255, (rng() % 256) * a / 255, (rng() % 256) * a / 255, a);
				}
			sprite->GenerateNormals();

			cells.assign(80 * 45, 0u);
			for (int i = 0; i < 120; ++i) cells[rng() % cells.size()] = 1u;

			list.cameraX = 13; list.cameraY = 7; list.time = 1.25f;
			for (int i = 0; i < 400; ++i)
			{
				PESpriteCmd s{};
				s.image = sprite.get(); s.srcW = 16; s.srcH = 16;
				s.x = static_cast<float>(rng() % (W + 40)) - 20 + list.cameraX;
				s.y = static_cast<float>(rng() % (H + 40)) - 20 + list.cameraY;
				s.sortY = s.y; s.layer = static_cast<uint8_t>(rng() % 3);
				switch (i % 6)
				{
				case 1: s.scale = 1.5f; break;
				case 2: s.rotation = 0.6f; break;
				case 3: s.flags = SpriteFlag_FlipX | SpriteFlag_FlipY; break;
				case 4: s.tint = PackRGBA(200, 120, 255, 255); s.emissive = 1.0f; break;
				case 5: s.flags = SpriteFlag_Additive | SpriteFlag_Unlit; break;
				default: break;
				}
				list.worldSprites.push_back(s);
			}
			for (int i = 0; i < 12; ++i)
			{
				PELightCmd l{};
				l.x = static_cast<float>(rng() % W) + list.cameraX; l.y = static_cast<float>(rng() % H) + list.cameraY;
				l.radius = 60.0f + (rng() % 60); l.color = { 1.0f, 0.5f + (rng() % 50) / 100.0f, 0.3f };
				l.flicker = 0.3f;
				list.lights.push_back(l);
			}
			list.uiRects.push_back({ 4, 4, 100, 20, PackRGBA(0, 0, 0, 160), 1 });
			PESpriteCmd ui{}; ui.image = sprite.get(); ui.srcW = 16; ui.srcH = 16; ui.x = 10; ui.y = 6; ui.layer = 2;
			list.uiSprites.push_back(ui);
			list.shadowGrid = { cells.data(), 80, 45, 8, 0.0f, 0.0f };
		}
	};

	std::vector<PEPixel> RenderWith(int workers, bool avx2, const PEDrawList& list)
	{
		simd::SetAVX2Enabled(avx2);
		PEJobSystem jobs(workers);
		PESoftRenderer r(jobs, W, H);
		r.Render(list);
		simd::SetAVX2Enabled(true);
		return { r.Output(), r.Output() + static_cast<size_t>(r.OutputWidth()) * r.OutputHeight() };
	}
}

TEST(Renderer, SameImageOnOneThreadAndManyThreads)
{
	// thread count changes nothing
	Scene s;
	const auto single = RenderWith(0, true, s.list);
	const auto multi  = RenderWith(15, true, s.list);
	ASSERT_EQ(single.size(), multi.size());
	EXPECT_TRUE(single == multi);
}

TEST(Renderer, AVX2MatchesScalarPath)
{
	if (!simd::IsAVX2Supported()) GTEST_SKIP() << "CPU has no AVX2";
	Scene s;
	const auto scalar = RenderWith(3, false, s.list);
	const auto avx    = RenderWith(3, true,  s.list);
	ASSERT_EQ(scalar.size(), avx.size());
	// allow one step rounding
	size_t worst = 0;
	for (size_t i = 0; i < scalar.size(); ++i)
	{
		const auto d = [&](uint32_t a, uint32_t b) { return a > b ? a - b : b - a; };
		worst = std::max<size_t>(worst, d(PixelR(scalar[i]), PixelR(avx[i])));
		worst = std::max<size_t>(worst, d(PixelG(scalar[i]), PixelG(avx[i])));
		worst = std::max<size_t>(worst, d(PixelB(scalar[i]), PixelB(avx[i])));
	}
	EXPECT_LE(worst, 1u);
}

TEST(Renderer, BlendOverPathsAgree)
{
	if (!simd::IsAVX2Supported()) GTEST_SKIP() << "CPU has no AVX2";
	std::mt19937 rng(7);
	std::vector<PEPixel> src(1037), a(1037), b;
	for (auto& p : src) { const uint32_t al = rng() % 256; p = PackRGBA((rng() % 256) * al / 255, (rng() % 256) * al / 255, (rng() % 256) * al / 255, al); }
	for (auto& p : a) p = PackRGBA(rng() % 256, rng() % 256, rng() % 256, 255);
	b = a;
	simd::detail::BlendOverScalar(a.data(), src.data(), static_cast<int>(src.size()));
	simd::detail::BlendOverAVX2(b.data(), src.data(), static_cast<int>(src.size()));
	EXPECT_TRUE(a == b);
}

TEST(Renderer, OpaqueUnlitSpriteLandsWhereExpected)
{
	PEImage img(4, 4, PackRGBA(255, 255, 255, 255));
	PEDrawList list;
	list.post.lighting = false; list.post.dither = false; list.post.bloomIntensity = 0; list.post.vignette = 0;
	list.clearColor = PackRGBA(0, 0, 0);
	list.cameraX = 100; list.cameraY = 50;
	PESpriteCmd s{}; s.image = &img; s.srcW = 4; s.srcH = 4; s.x = 110; s.y = 60; s.flags = SpriteFlag_Unlit;
	list.worldSprites.push_back(s);

	PEJobSystem jobs(2);
	PESoftRenderer r(jobs, W, H);
	r.Render(list);
	const PEPixel* out = r.Output();
	// world minus camera offset
	EXPECT_GT(PixelR(out[10 * W + 10]), 200u);
	EXPECT_GT(PixelR(out[13 * W + 13]), 200u);
	EXPECT_LT(PixelR(out[14 * W + 14]), 10u);
	EXPECT_LT(PixelR(out[9 * W + 9]), 10u);
}

TEST(Renderer, OutOfBoundsSourceRectIsRejected)
{
	PEImage img(8, 8, 0xFFFFFFFFu);
	PEDrawList list;
	PESpriteCmd s{}; s.image = &img; s.srcX = 4; s.srcW = 8; s.srcH = 8; // reads past image
	list.worldSprites.push_back(s);
	PEJobSystem jobs(1);
	PESoftRenderer r(jobs, W, H);
	r.Render(list); // must not crash
	EXPECT_EQ(r.Stats().visibleSprites, 0u);
}

TEST(Renderer, CrtTriplesOutputSize)
{
	PEDrawList list;
	list.post.crt = true;
	PEJobSystem jobs(1);
	PESoftRenderer r(jobs, W, H);
	r.Render(list);
	EXPECT_EQ(r.OutputWidth(), W * 3);
	EXPECT_EQ(r.OutputHeight(), H * 3);
}
