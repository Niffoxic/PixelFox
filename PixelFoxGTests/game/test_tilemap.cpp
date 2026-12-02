#include <gtest/gtest.h>

#include "world/tilemap.h"

using vn::TileMap;

TEST(TileMap, GenerationIsDeterministic)
{
	TileMap a, b;
	a.Generate(120, 90, 99u);
	b.Generate(120, 90, 99u);
	ASSERT_EQ(a.Props().size(), b.Props().size());
	for (int y = 0; y < 90; ++y)
		for (int x = 0; x < 120; ++x)
			ASSERT_EQ(a.Ground(x, y), b.Ground(x, y));
}

TEST(TileMap, StartPositionIsWalkable)
{
	TileMap m;
	m.Generate(160, 120, 0xF0C5u);
	EXPECT_FALSE(m.BoxBlocked(m.StartX() - 5, m.StartY() - 6, m.StartX() + 5, m.StartY()));
}

TEST(TileMap, SpawnsAreNotInsideWalls)
{
	TileMap m;
	m.Generate(160, 120, 0xF0C5u);
	ASSERT_FALSE(m.Spawns().empty());
	for (const auto& s : m.Spawns())
		EXPECT_FALSE(m.SolidAt(s.x, s.y)) << "spawn at " << s.x << "," << s.y;
}

TEST(TileMap, BorderIsSolid)
{
	TileMap m;
	m.Generate(60, 40, 1u);
	for (int x = 0; x < 60; ++x) { EXPECT_TRUE(m.SolidTile(x, 0)); EXPECT_TRUE(m.SolidTile(x, 39)); }
	EXPECT_TRUE(m.SolidTile(-1, 5));
	EXPECT_TRUE(m.SolidTile(5, 1000));
}

TEST(TileMap, MoveBoxStopsAtTheBorderWithoutTunnelling)
{
	TileMap m;
	m.Generate(60, 40, 1u);
	float cx = m.StartX(), cy = m.StartY() - 3;
	// huge dash stays inside
	for (int i = 0; i < 20; ++i) m.MoveBox(cx, cy, 5, 3, -400.0f, 0.0f);
	EXPECT_GE(cx - 5, static_cast<float>(TileMap::kTile));
	EXPECT_FALSE(m.BoxBlocked(cx - 5, cy - 3, cx + 5 - 0.01f, cy + 3 - 0.01f));
}

#include "world/flow_field.h"

TEST(FlowField, LeadsAroundAWall)
{
	TileMap m;
	m.Generate(160, 120, 0xF0C5u);
	vn::FlowField f;
	const float tx = m.StartX(), ty = m.StartY() - 2;
	f.Build(m, tx, ty);
	EXPECT_EQ(f.Distance(tx, ty), 0);

	// flow field reaches target
	int checked = 0;
	for (int oy = -30; oy <= 30 && checked < 20; oy += 6)
		for (int ox = -30; ox <= 30 && checked < 20; ox += 6)
		{
			float x = tx + ox * 8.0f, y = ty + oy * 8.0f;
			if (f.Distance(x, y) == vn::FlowField::kUnreached || f.Distance(x, y) < 10) continue;
			++checked;
			for (int step = 0; step < 4000 && f.Distance(x, y) > 1; ++step)
			{
				float dx, dy;
				ASSERT_TRUE(f.Direction(x, y, dx, dy));
				x += dx * 2.0f; y += dy * 2.0f;
				ASSERT_FALSE(m.SolidAt(x, y)) << "walked into a wall";
			}
			EXPECT_LE(f.Distance(x, y), 1);
		}
	EXPECT_GT(checked, 5);
}

TEST(TileMap, BossCraterIsSealedThenReachable)
{
	TileMap m;
	m.Generate(160, 120, 0xF0C5u);
	ASSERT_FALSE(m.GateTiles().empty()) << "the path never crosses the crater wall";
	ASSERT_FALSE(m.GateOpen());

	vn::FlowField f;
	f.Build(m, m.ArenaX(), m.ArenaY(), 120);
	EXPECT_EQ(f.Distance(m.StartX(), m.StartY() - 2), vn::FlowField::kUnreached) << "crater must be sealed";

	m.SetGateOpen(true);
	f.Build(m, m.ArenaX(), m.ArenaY(), 120);
	EXPECT_NE(f.Distance(m.StartX(), m.StartY() - 2), vn::FlowField::kUnreached) << "crater must be reachable once open";
}

TEST(TileMap, EveryZoneIsReachableFromTheShrine)
{
	TileMap m;
	m.Generate(160, 120, 0xF0C5u);
	vn::FlowField f;
	f.Build(m, m.StartX(), m.StartY() - 2, 120);
	for (const auto& s : m.Spawns())
	{
		if (s.kind == vn::SpawnKind::Boss) continue;
		EXPECT_NE(f.Distance(s.x, s.y - 2), vn::FlowField::kUnreached) << "spawn " << static_cast<int>(s.kind) << " at " << s.x << "," << s.y;
	}
}
