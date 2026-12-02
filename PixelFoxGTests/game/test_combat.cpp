#include <gtest/gtest.h>

#include <memory>

#include <flecs.h>

#include "core/actions.h"
#include "core/context.h"
#include "ecs/components.h"
#include "ecs/systems.h"
#include "fx/fx.h"
#include "pixel_engine/app/engine.h"
#include "world/tilemap.h"

using namespace vn;

namespace
{
	// headless gameplay systems
	struct Sim
	{
		pixel_engine::PEEngine engine; // input only never run
		TileMap map;
		Fx fx;
		GameContext ctx;
		std::unique_ptr<flecs::world> world;
		flecs::entity player;

		Sim()
		{
			map.Generate(80, 60, 5u);
			ctx.engine = &engine; ctx.map = &map; ctx.fx = &fx;
			BindDefaultActions(engine.Input());
			world = std::make_unique<flecs::world>();
			RegisterSystems(*world, ctx);
			player = SpawnPlayer(*world, ctx, map.StartX(), map.StartY());
			ctx.playerEntity = player;
		}

		void Tick(int n = 1)
		{
			for (int i = 0; i < n; ++i)
			{
				engine.Input().BeginTick();
				ctx.time += ctx.dt;
				world->progress(ctx.dt);
			}
		}

		void Press(UINT down, UINT up, WPARAM w = 0) { engine.Input().OnMessage(down, w, 0); engine.Input().OnMessage(up, w, 3 << 30); }
		void Attack() { Press(WM_LBUTTONDOWN, WM_LBUTTONUP); }
		void AimAt(float x, float y) { ctx.aimWorldX = x; ctx.aimWorldY = y; }
	};
}

TEST(Combat, SwordSwingDamagesEnemyInFront)
{
	Sim s;
	const float px = s.map.StartX(), py = s.map.StartY();
	auto goblin = SpawnEnemy(*s.world, s.ctx, EnemyKind::Goblin, px + 14, py);
	const float before = goblin.get<Health>().hp;

	s.AimAt(px + 40, py - 10);
	s.Attack();
	s.Tick(10);
	EXPECT_LT(goblin.get<Health>().hp, before);
}

TEST(Combat, SwingBehindDoesNotHit)
{
	Sim s;
	const float px = s.map.StartX(), py = s.map.StartY();
	auto goblin = SpawnEnemy(*s.world, s.ctx, EnemyKind::Goblin, px + 14, py);
	s.AimAt(px - 40, py - 10); // aim away from goblin
	s.Attack();
	s.Tick(10);
	EXPECT_FLOAT_EQ(goblin.get<Health>().hp, goblin.get<Health>().max);
}

TEST(Combat, OneSwingHitsAnEnemyOnlyOnce)
{
	Sim s;
	const float px = s.map.StartX(), py = s.map.StartY();
	auto goblin = SpawnEnemy(*s.world, s.ctx, EnemyKind::Goblin, px + 14, py);
	goblin.get_mut<Health>() = { 100, 100 };
	s.AimAt(px + 40, py - 10);
	s.Attack();
	s.Tick(20);
	EXPECT_FLOAT_EQ(goblin.get<Health>().hp, 98.0f); // first hit two damage
}

TEST(Combat, KilledEnemyDropsXPThatThePlayerCollects)
{
	Sim s;
	const float px = s.map.StartX(), py = s.map.StartY();
	auto goblin = SpawnEnemy(*s.world, s.ctx, EnemyKind::Goblin, px + 14, py);
	goblin.get_mut<Health>().hp = 1.0f;
	s.AimAt(px + 40, py - 10);
	s.Attack();
	s.Tick(10); // hitbox appears mid swing
	EXPECT_TRUE(goblin.has<Dead>());
	EXPECT_EQ(s.ctx.progress.kills, 1);

	s.Tick(240); // orbs scatter then home
	const Progress& pr = s.ctx.progress;
	EXPECT_GT(pr.xp + pr.level * 1000, 1000);
	EXPECT_GT(pr.essence, 0);
	int orbs = 0;
	s.world->each([&](const XPOrb&) { ++orbs; });
	EXPECT_EQ(orbs, 0);
}

TEST(Combat, EnemyAttacksHurtThePlayerWithInvulnerabilityAfter)
{
	Sim s;
	const float px = s.map.StartX(), py = s.map.StartY();
	SpawnEnemy(*s.world, s.ctx, EnemyKind::Goblin, px + 12, py);
	const float maxHp = s.player.get<Health>().max;

	s.Tick(60); // goblin winds up lunges
	const float hp = s.player.get<Health>().hp;
	EXPECT_LT(hp, maxHp);
	EXPECT_GT(s.player.get<Health>().invuln, 0.0f);
}

TEST(Combat, DashGivesInvulnerability)
{
	Sim s;
	s.Press(WM_KEYDOWN, WM_KEYUP, VK_SPACE);
	s.Tick(2);
	EXPECT_EQ(s.player.get<Player>().state, PlayerState::Dashing);
	EXPECT_GT(s.player.get<Health>().invuln, 0.0f);
	EXPECT_LT(s.player.get<Player>().stamina, s.player.get<Player>().maxStamina);
}

TEST(Combat, CastingCostsManaAndSpawnsABolt)
{
	Sim s;
	const float mana = s.player.get<Player>().mana;
	s.AimAt(s.map.StartX() + 50, s.map.StartY());
	s.Press(WM_RBUTTONDOWN, WM_RBUTTONUP);
	s.Tick(2);
	EXPECT_LT(s.player.get<Player>().mana, mana);
	int bolts = 0;
	s.world->each([&](const Projectile& p) { if (p.targets == Faction::Enemy) ++bolts; });
	EXPECT_EQ(bolts, 1);
}

TEST(Combat, PlayerDeathRaisesTheDeathEvent)
{
	Sim s;
	s.player.get_mut<Health>().hp = 0.0f;
	s.Tick(150);
	EXPECT_EQ(s.player.get<Player>().state, PlayerState::Dead);
	EXPECT_TRUE(s.ctx.playerDied);
}

TEST(Combat, BossEntersSecondPhaseAtHalfHealth)
{
	Sim s;
	const float px = s.map.StartX(), py = s.map.StartY();
	auto boss = SpawnEnemy(*s.world, s.ctx, EnemyKind::Boss, px + 60, py);
	boss.get_mut<Enemy>().dormant = false;
	boss.get_mut<Health>().hp = boss.get<Health>().max * 0.4f;
	s.Tick(3);
	EXPECT_EQ(boss.get<Enemy>().phase, 1);
}

TEST(Combat, EnemiesDoNotDieWithoutBeingAttacked)
{
	Sim s;
	const float px = s.map.StartX(), py = s.map.StartY();
	for (int i = 0; i < 6; ++i)
		SpawnEnemy(*s.world, s.ctx, i % 2 ? EnemyKind::Skeleton : EnemyKind::Goblin, px + 20 + i * 6, py + (i % 3) * 6);
	s.player.get_mut<Health>() = { 1000, 1000 };
	s.Tick(60 * 20);
	EXPECT_EQ(s.ctx.progress.kills, 0);
}


TEST(Combat, EliteDropsAShardThatIsCollectedAndSaved)
{
	Sim s;
	const float px = s.map.StartX(), py = s.map.StartY();
	auto elite = SpawnElite(*s.world, s.ctx, Zone::Grove, px + 16, py);
	EXPECT_GT(elite.get<Health>().max, 30.0f);
	elite.get_mut<Health>().hp = 0.5f;
	s.AimAt(px + 40, py - 14);
	s.Attack();
	s.Tick(10);
	EXPECT_TRUE(elite.has<Dead>());
	int shards = 0;
	s.world->each([&](const MoonShard&) { ++shards; });
	EXPECT_EQ(shards, 1);

	s.player.get_mut<Position>() = { px + 16, py }; // walk onto it
	s.Tick(60);
	EXPECT_TRUE(s.ctx.progress.shards[static_cast<size_t>(Zone::Grove)]);
	EXPECT_TRUE(s.ctx.progress.Flag("shard_new"));
	EXPECT_TRUE(s.ctx.requestSave);
}

TEST(Combat, PotionHealsHalfAndIsConsumed)
{
	Sim s;
	s.ctx.progress.potions = 2;
	s.player.get_mut<Health>().hp = 2.0f;
	s.Press(WM_KEYDOWN, WM_KEYUP, 'Q');
	s.Tick(2);
	EXPECT_FLOAT_EQ(s.player.get<Health>().hp, 2.0f + s.player.get<Health>().max * 0.5f);
	EXPECT_EQ(s.ctx.progress.potions, 1);
}

TEST(Combat, KillsCountTowardActiveQuestsOnly)
{
	Sim s;
	auto& p = s.ctx.progress;
	const float px = s.map.StartX(), py = s.map.StartY();
	auto killGoblin = [&]()
	{
		auto g = SpawnEnemy(*s.world, s.ctx, EnemyKind::Goblin, px + 30, py);
		g.get_mut<Health>().hp = 0.0f;
		s.Tick(2);
	};
	killGoblin();
	EXPECT_EQ(p.questCount[static_cast<size_t>(QuestId::CullGloomkin)], 0); // quest not accepted yet
	p.quests[static_cast<size_t>(QuestId::CullGloomkin)] = QuestState::Active;
	for (int i = 0; i < 10; ++i) killGoblin();
	EXPECT_EQ(p.quests[static_cast<size_t>(QuestId::CullGloomkin)], QuestState::ReadyToTurnIn);
}

TEST(Combat, SkillsChangeTheAttack)
{
	Sim s;
	s.ctx.progress.skills |= 1u << Skill_KeenEdge;
	const float px = s.map.StartX(), py = s.map.StartY();
	auto goblin = SpawnEnemy(*s.world, s.ctx, EnemyKind::Goblin, px + 14, py);
	goblin.get_mut<Health>() = { 100, 100 };
	s.AimAt(px + 40, py - 14);
	s.Attack();
	s.Tick(20);
	EXPECT_FLOAT_EQ(goblin.get<Health>().hp, 97.0f); // keen edge bonus damage
}

TEST(Combat, DormantBossDoesNotMove)
{
	Sim s;
	const float px = s.map.StartX(), py = s.map.StartY();
	auto boss = SpawnEnemy(*s.world, s.ctx, EnemyKind::Boss, px + 50, py);
	const Position start = boss.get<Position>();
	s.Tick(120);
	EXPECT_NEAR(boss.get<Position>().x, start.x, 2.0f);
	EXPECT_FLOAT_EQ(s.player.get<Health>().hp, s.player.get<Health>().max);
}
