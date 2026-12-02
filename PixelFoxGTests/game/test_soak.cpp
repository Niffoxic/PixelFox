#include <gtest/gtest.h>

#include <memory>
#include <random>

#include <flecs.h>

#include "core/actions.h"
#include "core/assets.h"
#include "core/context.h"
#include "ecs/components.h"
#include "ecs/systems.h"
#include "fx/fx.h"
#include "game.h"
#include "pixel_engine/app/engine.h"
#include "pixel_engine/gfx/soft_renderer.h"
#include "world/tilemap.h"
#include "pixel_engine/platform/crash_handler.h"

#include <filesystem>

using namespace vn;

// random input soak test
TEST(Soak, RandomPlayWithRendering)
{
	pixel_engine::InstallCrashHandler(std::filesystem::temp_directory_path().wstring(), "soak test", false);
	pixel_engine::PEEngine engine;
	Assets assets(VN_ASSET_DIR);
	TileMap map;
	Fx fx;
	GameContext ctx;
	ctx.engine = &engine; ctx.assets = &assets; ctx.map = &map; ctx.fx = &fx;
	LoadGameArt(assets, ctx);
	ASSERT_TRUE(ctx.player.Get(AnimSet::Walk, Dir4::Down).Valid()) << "art not found in " << VN_ASSET_DIR;

	map.Generate(160, 120, 0xF0C5u);
	BindDefaultActions(engine.Input());
	flecs::world world;
	RegisterSystems(world, ctx);
	for (const SpawnPoint& s : map.Spawns())
		SpawnEnemy(world, ctx, static_cast<EnemyKind>(static_cast<int>(s.kind)), s.x, s.y);
	ctx.playerEntity = SpawnPlayer(world, ctx, map.StartX(), map.StartY());

	pixel_engine::PEJobSystem jobs(3);
	pixel_engine::PESoftRenderer renderer(jobs, 640, 360);
	pixel_engine::PEDrawList list;
	auto& in = engine.Input();
	std::mt19937 rng(2024);
	const UINT keys[] = { 'W', 'A', 'S', 'D' };

	constexpr int kTicks = 60 * 60 * 3; // three minutes
	for (int t = 0; t < kTicks; ++t)
	{
		// random input
		for (UINT k : keys) in.OnMessage(rng() % 3 == 0 ? WM_KEYDOWN : WM_KEYUP, k, 0);
		if (rng() % 6 == 0)  { in.OnMessage(WM_LBUTTONDOWN, 0, 0); in.OnMessage(WM_LBUTTONUP, 0, 0); }
		if (rng() % 40 == 0) { in.OnMessage(WM_RBUTTONDOWN, 0, 0); in.OnMessage(WM_RBUTTONUP, 0, 0); }
		if (rng() % 50 == 0) { in.OnMessage(WM_KEYDOWN, VK_SPACE, 0); in.OnMessage(WM_KEYUP, VK_SPACE, 0); }
		const Position& pp = ctx.playerEntity.get<Position>();
		ctx.aimWorldX = pp.x + static_cast<float>(static_cast<int>(rng() % 200) - 100);
		ctx.aimWorldY = pp.y + static_cast<float>(static_cast<int>(rng() % 200) - 100);

		// packs and immortal player
		if (t % 600 == 0)
			for (int i = 0; i < 5; ++i)
				SpawnEnemy(world, ctx, static_cast<EnemyKind>(i % 4), pp.x + std::cos(i * 1.25f) * 40, pp.y + std::sin(i * 1.25f) * 30);
		if (t % 900 == 0) SpawnEnemy(world, ctx, EnemyKind::Boss, pp.x + 60, pp.y).get_mut<Enemy>().dormant = false;
		if (t % 1200 == 0) SpawnElite(world, ctx, static_cast<Zone>((t / 1200) % 3), pp.x - 50, pp.y);
		if (t == 60) { ctx.progress.skills = (1u << Skill_Count) - 1u; ctx.progress.potions = 3; } // all skills active
		if (t % 300 == 0) { in.OnMessage(WM_KEYDOWN, 'Q', 0); in.OnMessage(WM_KEYUP, 'Q', 0); }
		Health& hp = ctx.playerEntity.get_mut<Health>();
		if (hp.hp < 3) hp.hp = hp.max;

		in.BeginTick();
		ctx.time += ctx.dt;
		if (!fx.ConsumeHitstop(ctx.dt)) world.progress(ctx.dt);
		fx.Update(ctx.dt);

		const Position& p = ctx.playerEntity.get<Position>();
		ASSERT_TRUE(std::isfinite(p.x) && std::isfinite(p.y)) << "player position became NaN at tick " << t;

		if (t % 3 == 0)
		{
			list.Clear();
			ctx.camX = std::round(std::clamp(p.x - 320, 0.0f, map.PixelWidth() - 640));
			ctx.camY = std::round(std::clamp(p.y - 180, 0.0f, map.PixelHeight() - 360));
			list.cameraX = ctx.camX; list.cameraY = ctx.camY; list.time = ctx.time;
			map.DrawGround(list, ctx.tiles, ctx.camX, ctx.camY, 640, 360);
			list.shadowGrid = map.ShadowGrid();
			ExtractRenderables(world, ctx, list, 0.5f);
			fx.Draw(list, ctx.pixel, engine.Font(), 0.5f);
			renderer.Render(list);
		}
	}
	EXPECT_GT(ctx.progress.kills, 0);
}

TEST(Assets, CharacterSheetsUseVerticalFrames)
{
	// one column per direction
	Assets assets(VN_ASSET_DIR);
	const auto clips = assets.LoadSheet("art/hero/walk", true);
	ASSERT_TRUE(clips.contains("walk_left"));
	const Clip& c = clips.at("walk_left");
	EXPECT_EQ(c.frames, 4);
	EXPECT_EQ(c.FrameX(0), 32); EXPECT_EQ(c.FrameX(3), 32); // column two is left
	EXPECT_EQ(c.FrameY(0), 0);  EXPECT_EQ(c.FrameY(3), 48);
	EXPECT_EQ(assets.LoadSheet("art/hero/walk", false).at("walk_down").image, c.image); // shared not reloaded
}

TEST(Assets, CropRejectsRectanglesOutsideTheSheet)
{
	Assets assets(VN_ASSET_DIR);
	EXPECT_NE(assets.Crop("art/tiles/floor.png", 0, 0, 16, 16), nullptr);
	EXPECT_EQ(assets.Crop("art/tiles/floor.png", 100000, 0, 16, 16), nullptr);
	EXPECT_EQ(assets.Crop("art/tiles/missing.png", 0, 0, 16, 16), nullptr);
}

TEST(Assets, AdoptUnderAnExistingKeyKeepsTheOldImageAlive)
{
	Assets assets(VN_ASSET_DIR);
	const pixel_engine::PEImage* first = assets.Adopt("k", std::make_unique<pixel_engine::PEImage>(4, 4, 0xFFFFFFFFu));
	assets.Adopt("k", std::make_unique<pixel_engine::PEImage>(8, 8));
	EXPECT_EQ(first->Width(), 4); // still readable not freed
}
