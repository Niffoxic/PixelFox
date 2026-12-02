// vulpes noctis mit license
#pragma once

#include <array>
#include <cstdint>
#include <set>
#include <string>

namespace vn
{
	// skill tree

	enum class Branch : uint8_t { Blade, Arcane, Agility, Count };

	enum Skill : uint8_t
	{
		// blade branch
		Skill_KeenEdge, Skill_Momentum, Skill_Bloodthirst, Skill_Moonblade, Skill_Whirlwind,
		// arcane branch
		Skill_Focus, Skill_Wellspring, Skill_Splinter, Skill_Triad, Skill_Starfall,
		// agility branch
		Skill_Fleet, Skill_SecondWind, Skill_Shadowstep, Skill_TwinFang, Skill_Phantom,
		Skill_Count
	};

	struct SkillDef
	{
		Skill       id;
		Branch      branch;
		int         tier; // tier zero to four
		const char* name;
		const char* description;
	};

	const SkillDef& GetSkill(Skill s);
	const char*     BranchName(Branch b);

	// quest data

	enum class QuestId : uint8_t { MoonShards, CullGloomkin, SilenceSpores, Count };
	enum class QuestState : uint8_t { Unknown, Active, ReadyToTurnIn, Done };

	struct QuestDef
	{
		QuestId     id;
		const char* title;
		const char* objective;
		int         target; // kills or shards needed
	};
	const QuestDef& GetQuest(QuestId q);

	enum class Zone : uint8_t { Ruins, Grove, Marsh, Count };
	const char* ZoneName(Zone z);
	const char* ElderShardName(Zone z);

	// persistent state

	// saved player progress
	struct Progress
	{
		static constexpr int kVersion = 2;

		int level{ 1 }, xp{ 0 }, xpToNext{ 20 }, skillPoints{ 0 };
		int essence{ 0 };
		int potions{ 2 }, maxPotions{ 3 };
		float maxHp{ 10 }, maxMana{ 50 };
		uint32_t skills{ 0 }; // bit per skill

		std::array<bool, static_cast<size_t>(Zone::Count)> shards{};
		std::array<QuestState, static_cast<size_t>(QuestId::Count)> quests{};
		std::array<int, static_cast<size_t>(QuestId::Count)> questCount{};
		std::set<std::string> flags; // story flags

		float respawnX{ 0 }, respawnY{ 0 };
		bool  hasRespawn{ false };
		int   kills{ 0 };
		double playSeconds{ 0 };
		bool  bossDefeated{ false };
		int   shopHpBought{ 0 }, shopManaBought{ 0 };

		bool Has(Skill s) const noexcept { return (skills >> s) & 1u; }
		bool CanLearn(Skill s) const noexcept;
		bool Learn(Skill s);
		int  ShardCount() const noexcept;
		bool Flag(const std::string& f) const { return flags.contains(f); }

		// versioned json save
		bool Save(const std::string& path) const;
		bool Load(const std::string& path);
	};
} // namespace vn
