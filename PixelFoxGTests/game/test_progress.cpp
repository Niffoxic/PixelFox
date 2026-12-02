#include <gtest/gtest.h>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <set>

#include "core/assets.h"
#include "core/progress.h"
#include "ui/dialogue.h"

using namespace vn;

namespace
{
	std::string TempPath(const char* name) { return (std::filesystem::temp_directory_path() / name).string(); }
}

TEST(Progress, SaveLoadRoundTrip)
{
	Progress a;
	a.level = 7; a.xp = 13; a.skillPoints = 2; a.essence = 345; a.potions = 4; a.maxPotions = 5;
	a.maxHp = 18; a.maxMana = 70; a.skills = (1u << Skill_KeenEdge) | (1u << Skill_Fleet);
	a.shards = { true, false, true };
	a.quests[1] = QuestState::ReadyToTurnIn; a.questCount[1] = 10;
	a.flags = { "met_elder", "seal_open" };
	a.respawnX = 123.5f; a.respawnY = 456.0f; a.hasRespawn = true; a.kills = 99; a.bossDefeated = true;
	const std::string path = TempPath("vn_save_test.json");
	ASSERT_TRUE(a.Save(path));

	Progress b;
	ASSERT_TRUE(b.Load(path));
	EXPECT_EQ(b.level, 7); EXPECT_EQ(b.xp, 13); EXPECT_EQ(b.essence, 345); EXPECT_EQ(b.potions, 4);
	EXPECT_FLOAT_EQ(b.maxHp, 18); EXPECT_EQ(b.skills, a.skills);
	EXPECT_EQ(b.shards, a.shards);
	EXPECT_EQ(b.quests[1], QuestState::ReadyToTurnIn); EXPECT_EQ(b.questCount[1], 10);
	EXPECT_TRUE(b.Flag("seal_open"));
	EXPECT_FLOAT_EQ(b.respawnX, 123.5f); EXPECT_TRUE(b.bossDefeated);
	std::remove(path.c_str());
}

TEST(Progress, OldVersionIsUpgraded)
{
	const std::string path = TempPath("vn_save_v1.json");
	{
		std::ofstream out(path);
		out << "{ \"version\": 1, \"player\": { \"level\": 3, \"maxHp\": 12, \"maxMana\": 50 }, \"world\": {} }";
	}
	Progress p;
	ASSERT_TRUE(p.Load(path));
	EXPECT_EQ(p.level, 3);
	EXPECT_EQ(p.potions, 2); // v2 added potions
	std::remove(path.c_str());
}

TEST(Progress, RejectsDamagedOrFutureSaves)
{
	const std::string path = TempPath("vn_save_bad.json");
	Progress p; p.level = 42;
	auto write = [&](const char* text) { std::ofstream out(path, std::ios::trunc); out << text; };
	write("{ not json");
	EXPECT_FALSE(p.Load(path));
	write("{ \"version\": 99, \"player\": {}, \"world\": {} }");
	EXPECT_FALSE(p.Load(path));
	write("{ \"version\": 2, \"player\": { \"maxHp\": -5 }, \"world\": {} }");
	EXPECT_FALSE(p.Load(path));
	EXPECT_EQ(p.level, 42); // failed load keeps state
	std::remove(path.c_str());
}

TEST(Progress, SkillTreeRequiresTheTierAbove)
{
	Progress p;
	p.skillPoints = 2;
	EXPECT_FALSE(p.CanLearn(Skill_Momentum)); // needs keen edge first
	EXPECT_TRUE(p.Learn(Skill_KeenEdge));
	EXPECT_TRUE(p.Learn(Skill_Momentum));
	EXPECT_EQ(p.skillPoints, 0);
	EXPECT_FALSE(p.Learn(Skill_Fleet)); // no points left
	EXPECT_FALSE(p.Learn(Skill_KeenEdge)); // already learned
	p.skillPoints = 2;
	EXPECT_FALSE(p.Learn(Skill_Wellspring)); // focus first
	EXPECT_TRUE(p.Learn(Skill_Focus));
	const float mana = p.maxMana;
	EXPECT_TRUE(p.Learn(Skill_Wellspring));
	EXPECT_FLOAT_EQ(p.maxMana, mana + 20.0f);
}

TEST(Dialogue, ScriptHasNoBrokenLinks)
{
	Assets assets(VN_ASSET_DIR);
	Dialogue d;
	ASSERT_TRUE(d.Load(std::string(VN_ASSET_DIR) + "/data/dialogue.json", assets));
	EXPECT_GT(d.NodeCount(), 30u);
	for (const auto& b : d.BrokenLinks()) ADD_FAILURE() << "broken dialogue link: " << b;
}

TEST(Dialogue, EntriesPickTheFirstPassingConditionAndRunActions)
{
	Assets assets(VN_ASSET_DIR);
	Dialogue d;
	ASSERT_TRUE(d.Load(std::string(VN_ASSET_DIR) + "/data/dialogue.json", assets));
	std::set<std::string> flags;
	std::vector<std::string> actions;
	d.SetHooks(
		[&](const std::string& c) { return c[0] == '!' ? !flags.contains(c.substr(1)) : flags.contains(c); },
		[&](const std::string& a) { actions.push_back(a); if (a.rfind("set:", 0) == 0) flags.insert(a.substr(4)); },
		[](const std::string& t) { return t; });

	// intro on first meeting
	ASSERT_TRUE(d.Start("elder"));
	for (int i = 0; i < 400 && d.Active(); ++i) d.Update(10.0f, true, false, false);
	EXPECT_FALSE(d.Active());
	EXPECT_TRUE(flags.contains("met_elder"));
	EXPECT_NE(std::find(actions.begin(), actions.end(), "quest:MoonShards"), actions.end());

	// hub on second meeting
	actions.clear();
	ASSERT_TRUE(d.Start("elder"));
	for (int i = 0; i < 4; ++i) d.Update(10.0f, false, false, false);
	EXPECT_TRUE(d.Active());
	EXPECT_TRUE(std::find(actions.begin(), actions.end(), "set:met_elder") == actions.end());
}

TEST(Dialogue, BeatingTheBossLeadsToAnEndingAndTheCredits)
{
	Assets assets(VN_ASSET_DIR);
	Dialogue d;
	ASSERT_TRUE(d.Load(std::string(VN_ASSET_DIR) + "/data/dialogue.json", assets));
	std::set<std::string> flags = { "met_elder" };
	std::vector<std::string> actions;
	d.SetHooks(
		[&](const std::string& c)
		{
			if (c == "boss") return true;
			return c[0] == '!' ? !flags.contains(c.substr(1)) : flags.contains(c);
		},
		[&](const std::string& a) { actions.push_back(a); if (a.rfind("set:", 0) == 0) flags.insert(a.substr(4)); },
		[](const std::string& t) { return t; });

	for (bool second : { false, true }) // both endings
	{
		flags = { "met_elder" }; actions.clear();
		ASSERT_TRUE(d.Start("elder"));
		for (int i = 0; i < 100 && d.Active(); ++i) d.Update(10.0f, true, false, second);
		EXPECT_NE(std::find(actions.begin(), actions.end(), "credits"), actions.end());
		EXPECT_TRUE(flags.contains(second ? "ending_keeper" : "ending_sky"));
	}
}
