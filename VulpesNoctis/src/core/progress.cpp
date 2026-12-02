// vulpes noctis mit license
#include "progress.h"

#include <Windows.h>

#include <algorithm>
#include <fstream>

#include <nlohmann/json.hpp>

#include "event_log.h"

namespace
{
	constexpr vn::SkillDef kSkills[vn::Skill_Count] =
	{
		{ vn::Skill_KeenEdge,    vn::Branch::Blade,   0, "Keen Edge",    "Sword hits deal +1 damage." },
		{ vn::Skill_Momentum,    vn::Branch::Blade,   1, "Momentum",     "Longer combo window and a deeper lunge." },
		{ vn::Skill_Bloodthirst, vn::Branch::Blade,   2, "Bloodthirst",  "Sword kills restore 1 health." },
		{ vn::Skill_Moonblade,   vn::Branch::Blade,   3, "Moonblade",    "The third swing sends a piercing crescent wave." },
		{ vn::Skill_Whirlwind,   vn::Branch::Blade,   4, "Whirlwind",    "The third swing cuts all around you." },

		{ vn::Skill_Focus,       vn::Branch::Arcane,  0, "Focus",        "Arcane bolts deal +2 damage." },
		{ vn::Skill_Wellspring,  vn::Branch::Arcane,  1, "Wellspring",   "+20 max mana, mana returns twice as fast." },
		{ vn::Skill_Splinter,    vn::Branch::Arcane,  2, "Splinter",     "Bolts pierce through enemies." },
		{ vn::Skill_Triad,       vn::Branch::Arcane,  3, "Triad",        "Cast three bolts in a fan." },
		{ vn::Skill_Starfall,    vn::Branch::Arcane,  4, "Starfall",     "Casting at full mana releases a ring of twelve bolts." },

		{ vn::Skill_Fleet,       vn::Branch::Agility, 0, "Fleet",        "Move 12% faster." },
		{ vn::Skill_SecondWind,  vn::Branch::Agility, 1, "Second Wind",  "Dashing costs 40% less stamina." },
		{ vn::Skill_Shadowstep,  vn::Branch::Agility, 2, "Shadowstep",   "Dash further and stay untouchable longer." },
		{ vn::Skill_TwinFang,    vn::Branch::Agility, 3, "Twin Fang",    "Dashing through enemies cuts them." },
		{ vn::Skill_Phantom,     vn::Branch::Agility, 4, "Phantom",      "Each dash leaves an afterimage that bursts." },
	};

	constexpr vn::QuestDef kQuests[] =
	{
		{ vn::QuestId::MoonShards,    "The Shattered Moon", "Recover the three Moon Shards", 3 },
		{ vn::QuestId::CullGloomkin,  "Cull the Gloomkin",  "Slay gloomkin in the ruins",    10 },
		{ vn::QuestId::SilenceSpores, "Silence the Spores", "Slay rotcaps in the grove",      6 },
	};
}

const vn::SkillDef& vn::GetSkill(Skill s) { return kSkills[s]; }
const vn::QuestDef& vn::GetQuest(QuestId q) { return kQuests[static_cast<size_t>(q)]; }

const char* vn::BranchName(Branch b)
{
	switch (b)
	{
	case Branch::Blade:  return "BLADE";
	case Branch::Arcane: return "ARCANE";
	default:             return "AGILITY";
	}
}

const char* vn::ZoneName(Zone z)
{
	switch (z)
	{
	case Zone::Ruins: return "the Bone Ruins";
	case Zone::Grove: return "the Rotting Grove";
	default:          return "the Ember Marsh";
	}
}

const char* vn::ElderShardName(Zone z)
{
	switch (z)
	{
	case Zone::Ruins: return "Shard of Silence";
	case Zone::Grove: return "Shard of Growth";
	default:          return "Shard of Embers";
	}
}

bool vn::Progress::CanLearn(Skill s) const noexcept
{
	if (Has(s) || skillPoints <= 0) return false;
	const SkillDef& d = GetSkill(s);
	if (d.tier == 0) return true;
	// previous tier required
	for (const SkillDef& o : kSkills)
		if (o.branch == d.branch && o.tier == d.tier - 1) return Has(o.id);
	return false;
}

bool vn::Progress::Learn(Skill s)
{
	if (!CanLearn(s)) return false;
	skills |= (1u << s);
	--skillPoints;
	if (s == Skill_Wellspring) maxMana += 20;
	EventLog("learned skill {}", GetSkill(s).name);
	return true;
}

int vn::Progress::ShardCount() const noexcept
{
	int n = 0;
	for (bool b : shards) n += b ? 1 : 0;
	return n;
}

bool vn::Progress::Save(const std::string& path) const
{
	nlohmann::json j;
	j["version"] = kVersion;
	j["player"] = {
		{ "level", level }, { "xp", xp }, { "xpToNext", xpToNext }, { "skillPoints", skillPoints },
		{ "essence", essence }, { "potions", potions }, { "maxPotions", maxPotions },
		{ "maxHp", maxHp }, { "maxMana", maxMana }, { "skills", skills },
	};
	j["world"] = {
		{ "respawnX", respawnX }, { "respawnY", respawnY }, { "hasRespawn", hasRespawn },
		{ "shards", shards }, { "bossDefeated", bossDefeated },
	};
	nlohmann::json q = nlohmann::json::array();
	for (size_t i = 0; i < quests.size(); ++i) q.push_back({ { "state", static_cast<int>(quests[i]) }, { "count", questCount[i] } });
	j["quests"] = q;
	j["flags"] = flags;
	j["stats"] = { { "kills", kills }, { "playSeconds", playSeconds }, { "shopHp", shopHpBought }, { "shopMana", shopManaBought } };

	// atomic save via temp
	const std::string tmp = path + ".tmp";
	{
		std::ofstream out(tmp, std::ios::trunc);
		if (!out) return false;
		out << j.dump(2);
		if (!out) return false;
	}
	return MoveFileExA(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != FALSE;
}

bool vn::Progress::Load(const std::string& path)
{
	std::ifstream in(path);
	if (!in) return false;
	nlohmann::json j;
	try { in >> j; }
	catch (...) { EventLog("save: unreadable file"); return false; }

	try
	{
		const int version = j.value("version", 1);
		if (version > kVersion) { EventLog("save: written by a newer game ({})", version); return false; }

		Progress p{};
		const auto& pl = j.at("player");
		p.level = pl.value("level", 1); p.xp = pl.value("xp", 0); p.xpToNext = pl.value("xpToNext", 20);
		p.skillPoints = pl.value("skillPoints", 0); p.essence = pl.value("essence", 0);
		p.potions = pl.value("potions", 2); p.maxPotions = pl.value("maxPotions", 3);
		p.maxHp = pl.value("maxHp", 10.0f); p.maxMana = pl.value("maxMana", 50.0f);
		p.skills = pl.value("skills", 0u);

		const auto& w = j.at("world");
		p.respawnX = w.value("respawnX", 0.0f); p.respawnY = w.value("respawnY", 0.0f);
		p.hasRespawn = w.value("hasRespawn", false);
		p.bossDefeated = w.value("bossDefeated", false);
		if (w.contains("shards"))
			for (size_t i = 0; i < p.shards.size() && i < w["shards"].size(); ++i) p.shards[i] = w["shards"][i].get<bool>();

		if (j.contains("quests"))
			for (size_t i = 0; i < p.quests.size() && i < j["quests"].size(); ++i)
			{
				p.quests[i] = static_cast<QuestState>(std::clamp(j["quests"][i].value("state", 0), 0, 3));
				p.questCount[i] = j["quests"][i].value("count", 0);
			}
		if (j.contains("flags")) for (const auto& f : j["flags"]) p.flags.insert(f.get<std::string>());
		if (j.contains("stats"))
		{
			p.kills = j["stats"].value("kills", 0); p.playSeconds = j["stats"].value("playSeconds", 0.0);
			p.shopHpBought = j["stats"].value("shopHp", 0); p.shopManaBought = j["stats"].value("shopMana", 0);
		}

		// upgrade v1 to v2
		if (version < 2) { p.potions = 2; p.maxPotions = 3; }

		// clamp damaged values
		if (!(p.maxHp > 0 && p.maxHp < 1000) || !(p.maxMana > 0 && p.maxMana < 1000)) return false;
		p.skills &= (1u << Skill_Count) - 1u;

		*this = std::move(p);
		return true;
	}
	catch (const std::exception& ex)
	{
		EventLog("save: bad data ({})", ex.what());
		return false;
	}
}
