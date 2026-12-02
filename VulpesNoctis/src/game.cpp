// vulpes noctis mit license
#include "game.h"

#include <ShlObj.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <format>
#include <fstream>
#include <unordered_map>

#include <nlohmann/json.hpp>

#include "core/actions.h"
#include "core/event_log.h"
#include "ecs/systems.h"
#include "game_ui_shared.h"

using namespace pixel_engine;
namespace fs = std::filesystem;

namespace
{
	fs::path UserDataDir()
	{
		PWSTR path = nullptr;
		fs::path dir = ".";
		if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &path)))
		{
			dir = fs::path(path) / "VulpesNoctis";
			CoTaskMemFree(path);
		}
		std::error_code ec;
		fs::create_directories(dir, ec);
		return dir;
	}

	vn::QuestId QuestFromName(const std::string& name)
	{
		if (name == "CullGloomkin")  return vn::QuestId::CullGloomkin;
		if (name == "SilenceSpores") return vn::QuestId::SilenceSpores;
		return vn::QuestId::MoonShards;
	}
}

// settings io

bool vn::Settings::Load(const std::string& path)
{
	std::ifstream in(path);
	if (!in) return false;
	std::string key; int value;
	while (in >> key >> value)
	{
		for (const auto& t : ui::kToggles)
		{
			std::string k = t.label;
			std::erase(k, ' ');
			if (k == key) this->*t.field = value != 0;
		}
		if (key == "MusicVolume") musicVolume = std::clamp(value, 0, 10);
		if (key == "SfxVolume")   sfxVolume   = std::clamp(value, 0, 10);
	}
	return true;
}

bool vn::Settings::Save(const std::string& path) const
{
	std::ofstream out(path, std::ios::trunc);
	if (!out) return false;
	for (const auto& t : ui::kToggles)
	{
		std::string k = t.label;
		std::erase(k, ' ');
		out << k << ' ' << (this->*t.field ? 1 : 0) << '\n';
	}
	out << "MusicVolume " << musicVolume << "\nSfxVolume " << sfxVolume << '\n';
	return true;
}

// art loading

bool vn::LoadSheetAnimSet(Assets& a, AnimSet& set, const std::string& folder)
{
	// combat sheet preferred
	struct Action { AnimSet::ClipId id; const char* file; bool loop; float fps; };
	const Action actions[] =
	{
		{ AnimSet::Idle, "idle", true, 6 }, { AnimSet::Walk, "walk", true, 10 }, { AnimSet::Attack, "attack", false, 14 },
		{ AnimSet::Hurt, "hurt", false, 10 }, { AnimSet::Death, "death", false, 8 },
	};
	const char* dirNames[4] = { "down", "up", "left", "right" };
	const auto combatLoop = a.LoadSheet(folder + "/combat", true);
	const auto combatOnce = a.LoadSheet(folder + "/combat", false);

	bool any = false;
	for (const auto& act : actions)
	{
		const auto& combat = act.loop ? combatLoop : combatOnce;
		const auto own = a.LoadSheet(folder + "/" + act.file, act.loop);
		for (int d = 0; d < 4; ++d)
		{
			const std::string name = std::string(act.file) + "_" + dirNames[d];
			const Clip* c = combat.contains(name) ? &combat.at(name) : (own.contains(name) ? &own.at(name) : nullptr);
			if (!c) continue;
			set.clips[act.id][d] = *c;
			set.clips[act.id][d].fps = act.fps;
			set.clips[act.id][d].loop = act.loop;
			any = true;
		}
		// deaths use side row
		if (act.id == AnimSet::Death)
			if (const auto r = own.find("death_right"); r != own.end())
				for (int d = 0; d < 4; ++d) { set.clips[AnimSet::Death][d] = r->second; set.clips[AnimSet::Death][d].fps = act.fps; set.clips[AnimSet::Death][d].loop = false; }
	}
	if (!any) return false;

	// fallback missing clips
	for (int d = 0; d < 4; ++d)
	{
		if (!set.clips[AnimSet::Dash][d].Valid()) { set.clips[AnimSet::Dash][d] = set.clips[AnimSet::Walk][d]; set.clips[AnimSet::Dash][d].fps *= 2.0f; }
		if (!set.clips[AnimSet::Cast][d].Valid())   set.clips[AnimSet::Cast][d] = set.clips[AnimSet::Attack][d];
		if (!set.clips[AnimSet::Idle][d].Valid() && set.clips[AnimSet::Walk][d].Valid())
		{
			set.clips[AnimSet::Idle][d] = set.clips[AnimSet::Walk][d];
			set.clips[AnimSet::Idle][d].frames = 1;
		}
	}
	return true;
}

void vn::LoadGameArt(Assets& a, GameContext& ctx)
{
	// code drawn effects
	ctx.pixel         = a.Adopt("gen/pixel", procedural::MakePixel());
	ctx.slash         = a.Adopt("gen/slash", procedural::MakeSlashArc(32));
	ctx.bolt          = a.Adopt("gen/bolt", procedural::MakeBolt(8));
	ctx.contactShadow = a.Adopt("gen/shadow", procedural::MakeSoftCircle(16, PackRGBA(0, 0, 0, 120)));
	ctx.glow          = a.Adopt("gen/glow", procedural::MakeSoftCircle(6, 0xFFFFFFFFu));
	ctx.torch         = a.Adopt("gen/torch", procedural::MakeTorch());
	ctx.shrine        = a.Adopt("gen/shrine", procedural::MakeShrine());
	ctx.gateRune      = a.Adopt("gen/gate", procedural::MakeGateRune());
	ctx.shardIcon     = a.Image("art/ui/shard.png", false);
	ctx.potionIcon    = a.Image("art/ui/potion.png", false);
	if (!ctx.shardIcon)  ctx.shardIcon  = a.Adopt("gen/shard", procedural::MakeBolt(12));
	if (!ctx.potionIcon) ctx.potionIcon = a.Adopt("gen/potion", procedural::MakeSoftCircle(10, PackRGBA(220, 60, 70)));
	for (int i = 0; i < Skill_Count; ++i)
		ctx.skillIcons[static_cast<size_t>(i)] = a.Image(std::format("art/ui/skills/{:02}.png", i), false);

	// tiles and props
	std::ifstream in(a.Root() / "data" / "tiles.json");
	nlohmann::json layout;
	if (in) { try { in >> layout; } catch (...) { layout = {}; } }
	auto sheetPath = [](const std::string& name) { return "art/tiles/" + name + ".png"; };
	auto atlas = std::make_unique<PEImage>(TileMap::kTile * Tile_Count, TileMap::kTile);
	if (layout.contains("tiles"))
		for (size_t i = 0; i < layout["tiles"].size() && i < Tile_Count; ++i)
		{
			const auto& t = layout["tiles"][i];
			const PEImage* cell = a.Crop(sheetPath(t.value("sheet", "")), t.value("x", 0), t.value("y", 0), TileMap::kTile, TileMap::kTile);
			if (!cell) continue;
			for (int y = 0; y < TileMap::kTile; ++y)
				std::copy_n(cell->Row(y), TileMap::kTile, atlas->Row(y) + i * TileMap::kTile);
		}
	// night palette multiply
	PEColor tint{ 1.0f, 1.0f, 1.0f };
	if (layout.contains("tint") && layout["tint"].size() == 3)
		tint = { layout["tint"][0].get<float>(), layout["tint"][1].get<float>(), layout["tint"][2].get<float>() };
	ctx.propTint = PackRGBA(static_cast<uint32_t>(tint.r * 255), static_cast<uint32_t>(tint.g * 255), static_cast<uint32_t>(tint.b * 255));
	for (int y = 0; y < atlas->Height(); ++y)
		for (int x = 0; x < atlas->Width(); ++x)
		{
			const PEPixel p = atlas->Row(y)[x];
			atlas->Row(y)[x] = PackRGBA(static_cast<uint32_t>(PixelR(p) * tint.r), static_cast<uint32_t>(PixelG(p) * tint.g),
				static_cast<uint32_t>(PixelB(p) * tint.b), PixelA(p));
		}
	atlas->GenerateNormals(1.2f);
	ctx.tiles = a.Adopt("gen/tiles", std::move(atlas));

	auto props = [&](const char* key, auto& out)
	{
		if (!layout.contains(key)) return;
		for (size_t i = 0; i < out.size(); ++i)
		{
			const auto& r = layout[key][i % layout[key].size()];
			out[i] = a.Crop(sheetPath(r[0].get<std::string>()), r[1].get<int>(), r[2].get<int>(), r[3].get<int>(), r[4].get<int>());
		}
	};
	props("trees", ctx.trees);
	props("rocks", ctx.rocks);

	// character sheets
	LoadSheetAnimSet(a, ctx.player,      "art/hero");
	LoadSheetAnimSet(a, ctx.elder,       "art/npc/elder");
	LoadSheetAnimSet(a, ctx.merchant,    "art/npc/merchant");
	LoadSheetAnimSet(a, ctx.goblin,      "art/enemies/gloomkin");
	LoadSheetAnimSet(a, ctx.skeleton,    "art/enemies/sentinel");
	LoadSheetAnimSet(a, ctx.mushroom,    "art/enemies/rotcap");
	LoadSheetAnimSet(a, ctx.rotcapElite, "art/enemies/rotcap_elite");
	LoadSheetAnimSet(a, ctx.fireDog,     "art/enemies/emberskull");
	LoadSheetAnimSet(a, ctx.boss,        "art/enemies/ashborn");

	// dialogue portraits
	for (const char* p : { "art/portraits/elder", "art/portraits/hero", "art/portraits/merchant", "art/portraits/ashborn" })
		a.Image(std::string(p) + ".png", false);
}

// game init

bool vn::Game::OnInit(PEEngine& engine)
{
	m_pEngine = &engine;
	m_bDevMode = std::string(GetCommandLineA()).find("--dev") != std::string::npos;

	const fs::path data = UserDataDir();
	m_settingsPath = (data / "settings.ini").string();
	m_bindingsPath = (data / "controls.ini").string();
	m_savePath     = (data / "save.json").string();
	std::error_code shotEc;
	fs::create_directories(data / "screenshots", shotEc);
	engine.SetScreenshotDirectory((data / "screenshots").string());
	if (std::string(GetCommandLineA()).find("--record") != std::string::npos)
	{
		// trailer frame capture
		std::error_code recEc;
		fs::remove_all(data / "record", recEc);
		fs::create_directories(data / "record", recEc);
		engine.StartRecording((data / "record").string());
	}
	m_settings.Load(m_settingsPath);
	StartSessionLog((data / "session.log").string());
	EventLog("session start; engine start-up: {}", engine.StartupReport());

	BindDefaultActions(engine.Input());
	engine.Input().LoadBindings(m_bindingsPath);

	fs::path root = "assets";
	if (!fs::exists(root))
	{
		char exe[MAX_PATH]{};
		GetModuleFileNameA(nullptr, exe, MAX_PATH);
		root = fs::path(exe).parent_path() / "assets";
	}
	m_pAssets = std::make_unique<Assets>(root);
	LoadGameArt(*m_pAssets, m_ctx);

	m_ctx.engine = &engine;
	m_ctx.assets = m_pAssets.get();
	m_ctx.map    = &m_map;
	m_ctx.fx     = &m_fx;
	m_ctx.sound  = &m_sound;
	m_sound.Load(engine.Audio(), root / "audio");

	if (!m_dialogue.Load((root / "data" / "dialogue.json").string(), *m_pAssets))
		EventLog("dialogue: data/dialogue.json missing");
	SetupDialogueHooks();
	EventLog("assets, audio and dialogue loaded");

	Progress probe;
	m_bHasSave = probe.Load(m_savePath);

	StartWorld(false); // world behind title
	m_screen = Screen::Title;
	ApplySettings();
	return true;
}

void vn::Game::StartWorld(bool continueSave)
{
	if (m_pWorld) m_pEngine->WaitForRenderIdle();
	m_pWorld = std::make_unique<flecs::world>();
	flecs::world& w = *m_pWorld;

	m_fx.Clear();
	m_map.Generate(160, 120, 0xF0C5u);
	m_ctx.progress = Progress{};
	if (continueSave && !m_ctx.progress.Load(m_savePath)) EventLog("save: could not load, starting fresh");
	Progress& prog = m_ctx.progress;
	m_ctx.bossDefeated = false; m_ctx.playerDied = false; m_ctx.bannerTime = 0;

	RegisterSystems(w, m_ctx);

	for (const Prop& p : m_map.Props())
	{
		if (p.kind == PropKind::Torch)  SpawnTorch(w, m_ctx, p.x, p.y);
		if (p.kind == PropKind::Shrine) SpawnShrine(w, m_ctx, p.x, p.y);
	}
	SpawnNpc(w, m_ctx, NpcKind::Elder, m_map.ElderX(), m_map.ElderY());
	SpawnNpc(w, m_ctx, NpcKind::Merchant, m_map.MerchantX(), m_map.MerchantY());

	m_boss = {};
	for (const SpawnPoint& s : m_map.Spawns())
	{
		switch (s.kind)
		{
		case SpawnKind::EliteSentinel: if (!prog.shards[0]) SpawnElite(w, m_ctx, Zone::Ruins, s.x, s.y); break;
		case SpawnKind::EliteRotcap:   if (!prog.shards[1]) SpawnElite(w, m_ctx, Zone::Grove, s.x, s.y); break;
		case SpawnKind::EliteHound:    if (!prog.shards[2]) SpawnElite(w, m_ctx, Zone::Marsh, s.x, s.y); break;
		case SpawnKind::Boss:          if (!prog.bossDefeated) m_boss = SpawnEnemy(w, m_ctx, EnemyKind::Boss, s.x, s.y); break;
		default:
		{
			const EnemyKind k = s.kind == SpawnKind::Goblin ? EnemyKind::Goblin : s.kind == SpawnKind::Skeleton ? EnemyKind::Skeleton
				: s.kind == SpawnKind::Mushroom ? EnemyKind::Mushroom : EnemyKind::FireDog;
			SpawnEnemy(w, m_ctx, k, s.x, s.y);
		}
		}
	}

	m_map.SetGateOpen(prog.Flag("seal_open") || prog.bossDefeated);
	if (!prog.hasRespawn) { prog.respawnX = m_map.StartX(); prog.respawnY = m_map.StartY(); }
	m_ctx.playerEntity = SpawnPlayer(w, m_ctx, prog.respawnX, prog.respawnY);
	Health& hp = m_ctx.playerEntity.get_mut<Health>(); hp.max = prog.maxHp; hp.hp = hp.max;
	Player& pl = m_ctx.playerEntity.get_mut<Player>(); pl.maxMana = prog.maxMana; pl.mana = pl.maxMana;
	m_fIntroTimer = prog.Flag("met_elder") ? -1.0f : 1.2f;
	UpdateCamera(0.0f, true);
}

void vn::Game::Respawn()
{
	flecs::entity p = m_ctx.playerEntity;
	if (!p.is_alive()) return;
	Progress& prog = m_ctx.progress;
	Position& pos = p.get_mut<Position>();
	pos = { prog.respawnX, prog.respawnY };
	p.get_mut<PrevPosition>() = { pos.x, pos.y };
	Health& hp = p.get_mut<Health>(); hp.max = prog.maxHp; hp.hp = hp.max; hp.invuln = 1.5f;
	Player& pl = p.get_mut<Player>();
	pl.state = PlayerState::Normal; pl.stateTime = 0; pl.mana = pl.maxMana; pl.stamina = pl.maxStamina;
	prog.essence -= prog.essence / 4; // death costs quarter essence
	m_ctx.playerDied = false;
	UpdateCamera(0.0f, true);
}

void vn::Game::SaveProgress()
{
	if (m_ctx.progress.Save(m_savePath)) { m_bHasSave = true; EventLog("saved"); }
	else EventLog("save failed: {}", m_savePath);
}

void vn::Game::Go(Screen s)
{
	EventLog("screen {} -> {}", static_cast<int>(m_screen), static_cast<int>(s));
	m_screen = s;
	m_nCursor = 0;
	m_fScreenTime = 0;
}

void vn::Game::ApplySettings()
{
	m_pEngine->Window().SetFullscreen(m_settings.fullscreen);
	m_pEngine->SetVSync(m_settings.vsync);
	m_pEngine->SetProfilerVisible(m_settings.showFps);
	m_pEngine->Audio().SetBusVolume(PEBus::Music, m_settings.musicVolume / 10.0f);
	m_pEngine->Audio().SetBusVolume(PEBus::Sfx, m_settings.sfxVolume / 10.0f);
	m_pEngine->Audio().SetBusVolume(PEBus::Ui, m_settings.sfxVolume / 10.0f);
	m_settings.Save(m_settingsPath);
}

void vn::Game::OnShutdown(PEEngine& engine)
{
	m_settings.showFps = engine.ProfilerVisible();
	m_settings.fullscreen = engine.Window().IsFullscreen();
	m_settings.Save(m_settingsPath);
	engine.Input().SaveBindings(m_bindingsPath);
	if (m_screen != Screen::Title && m_ctx.progress.Flag("met_elder")) SaveProgress();
	m_pWorld.reset();
}

// dialogue hooks

void vn::Game::SetupDialogueHooks()
{
	m_dialogue.SetHooks(
		[this](const std::string& c) { return CheckCondition(c); },
		[this](const std::string& a) { RunAction(a); },
		[this](const std::string& text)
		{
			std::string out = text;
			auto replace = [&](const std::string& key, const std::string& value)
			{
				for (size_t p = out.find(key); p != std::string::npos; p = out.find(key, p + value.size()))
					out.replace(p, key.size(), value);
			};
			replace("{shards}", std::to_string(m_ctx.progress.ShardCount()));
			replace("{lastshard}", ElderShardName(static_cast<Zone>(m_ctx.lastShardZone)));
			return out;
		});
}

bool vn::Game::CheckCondition(const std::string& raw) const
{
	if (raw.empty()) return true;
	if (raw[0] == '!') return !CheckCondition(raw.substr(1));
	const Progress& p = m_ctx.progress;
	if (raw == "boss") return p.bossDefeated;
	if (raw.rfind("shards>=", 0) == 0) return p.ShardCount() >= std::atoi(raw.c_str() + 8);
	if (raw.rfind("quest:", 0) == 0)
	{
		// quest state condition
		const size_t c2 = raw.find(':', 6);
		const QuestId q = QuestFromName(raw.substr(6, c2 - 6));
		const std::string state = c2 == std::string::npos ? "active" : raw.substr(c2 + 1);
		const QuestState s = p.quests[static_cast<size_t>(q)];
		if (state == "unknown") return s == QuestState::Unknown;
		if (state == "active")  return s == QuestState::Active || s == QuestState::ReadyToTurnIn;
		if (state == "ready")   return s == QuestState::ReadyToTurnIn;
		if (state == "done")    return s == QuestState::Done;
		return false;
	}
	return p.Flag(raw);
}

void vn::Game::RunAction(const std::string& a)
{
	Progress& p = m_ctx.progress;
	EventLog("action {}", a);
	auto arg = [&](size_t prefix) { return a.substr(prefix); };

	if (a.rfind("set:", 0) == 0)        p.flags.insert(arg(4));
	else if (a.rfind("clear:", 0) == 0) p.flags.erase(arg(6));
	else if (a.rfind("quest:", 0) == 0)
	{
		const QuestId q = QuestFromName(arg(6));
		auto& s = p.quests[static_cast<size_t>(q)];
		if (s == QuestState::Unknown)
		{
			s = QuestState::Active;
			if (q == QuestId::MoonShards) p.questCount[static_cast<size_t>(q)] = p.ShardCount();
			Banner(m_ctx, "NEW QUEST", GetQuest(q).title, 2.5f);
		}
	}
	else if (a.rfind("complete:", 0) == 0)
	{
		p.quests[static_cast<size_t>(QuestFromName(arg(9)))] = QuestState::Done;
		m_sound.Play(Sfx::UiConfirm);
		m_ctx.requestSave = true;
	}
	else if (a.rfind("give:potion:", 0) == 0) p.potions = std::min(p.maxPotions, p.potions + std::atoi(a.c_str() + 12));
	else if (a.rfind("essence:", 0) == 0)     p.essence += std::atoi(a.c_str() + 8);
	else if (a == "skillpoint")               { ++p.skillPoints; Banner(m_ctx, "SKILL POINT", "Press [TAB] to open the skill tree"); }
	else if (a == "heal" && m_ctx.playerEntity.is_alive())
	{
		Health& hp = m_ctx.playerEntity.get_mut<Health>(); hp.hp = hp.max;
		Player& pl = m_ctx.playerEntity.get_mut<Player>(); pl.mana = pl.maxMana; pl.stamina = pl.maxStamina;
	}
	else if (a == "shop")    m_bPendingShop = true;
	else if (a == "credits") m_bPendingCredits = true;
}

// game update

void vn::Game::UpdateMenu(int itemCount, int& cursor)
{
	PEInput& in = m_pEngine->Input();
	const int before = cursor;
	if (in.ActionPressed(Act_MenuUp))   cursor = (cursor + itemCount - 1) % itemCount;
	if (in.ActionPressed(Act_MenuDown)) cursor = (cursor + 1) % itemCount;
	if (in.ActionPressed(Act_Confirm))  m_sound.Play(Sfx::UiConfirm, 0.6f);
	// left stick menus
	static float stickRepeat = 0.0f;
	stickRepeat -= m_pEngine->TickDelta();
	if (std::fabs(in.LeftStickY()) > 0.6f && stickRepeat <= 0.0f)
	{
		cursor = (cursor + (in.LeftStickY() > 0 ? 1 : itemCount - 1)) % itemCount;
		stickRepeat = 0.22f;
	}
	if (std::fabs(in.LeftStickY()) < 0.3f) stickRepeat = 0.0f;
	if (cursor != before) m_sound.Play(Sfx::UiMove, 0.5f);
}

void vn::Game::UpdateCamera(float dt, bool snap)
{
	const flecs::entity p = m_ctx.playerEntity;
	if (!p.is_alive()) return;
	const Position& pos = p.get<Position>();
	const Player& pl = p.get<Player>();

	// look toward aim
	const float lookX = pl.aimX * 22.0f, lookY = pl.aimY * 14.0f;
	const float tx = pos.x + lookX, ty = pos.y - 8.0f + lookY;
	m_fPrevCamX = m_fCamX; m_fPrevCamY = m_fCamY;
	if (snap) { m_fCamX = m_fPrevCamX = tx; m_fCamY = m_fPrevCamY = ty; return; }
	const float k = 1.0f - std::exp(-7.0f * dt);
	m_fCamX += (tx - m_fCamX) * k;
	m_fCamY += (ty - m_fCamY) * k;
}

void vn::Game::OnFixedUpdate(PEEngine& engine, float dt)
{
	PEInput& in = engine.Input();
	m_fScreenTime += dt;
	m_ctx.dt = dt;
	m_settings.showFps = engine.ProfilerVisible();

	// music follows screen
	switch (m_screen)
	{
	case Screen::Title: case Screen::Credits: m_sound.PlayMusic(Music::Title); break;
	case Screen::Settings: break;
	default: m_sound.PlayMusic(m_fBossBar > 0.5f && m_focusEnemy == m_boss && m_boss ? Music::Boss : Music::Forest); break;
	}
	if (m_ctx.playerEntity.is_alive()) m_sound.SetListener(m_ctx.playerEntity.get<Position>().x);

	switch (m_screen)
	{
	case Screen::Title:
	{
		// world lives behind title
		m_ctx.time += dt;
		m_fPrevCamX = m_fCamX; m_fPrevCamY = m_fCamY;
		m_fCamX = m_map.StartX() + std::sin(m_ctx.time * 0.12f) * 60.0f;
		m_fCamY = m_map.StartY() - 30.0f + std::cos(m_ctx.time * 0.09f) * 30.0f;
		m_fx.Update(dt);
		const int count = m_bHasSave ? 4 : 3;
		UpdateMenu(count, m_nCursor);
		if (in.ActionPressed(Act_Confirm))
		{
			const int item = m_bHasSave ? m_nCursor : m_nCursor + 1;
			if (item == 0)      { StartWorld(true);  Go(Screen::Playing); }
			else if (item == 1) { StartWorld(false); Go(Screen::Playing); }
			else if (item == 2) { m_settingsReturn = Screen::Title; Go(Screen::Settings); }
			else engine.Quit();
		}
		return;
	}

	case Screen::Paused:
		UpdateMenu(3, m_nCursor);
		if (in.ActionPressed(Act_Pause) || in.ActionPressed(Act_Back)) { Go(Screen::Playing); return; }
		if (in.ActionPressed(Act_Confirm))
		{
			if (m_nCursor == 0) Go(Screen::Playing);
			else if (m_nCursor == 1) { m_settingsReturn = Screen::Paused; Go(Screen::Settings); }
			else
			{
				if (m_ctx.progress.Flag("met_elder")) SaveProgress();
				m_bHasSave = m_bHasSave || m_ctx.progress.Flag("met_elder");
				StartWorld(false);
				Go(Screen::Title);
			}
		}
		return;

	case Screen::Settings: UpdateSettings(); return;
	case Screen::Skills:   UpdateSkills();   return;
	case Screen::Shop:     UpdateShop();     return;

	case Screen::Dialogue:
		m_fx.Update(dt);
		m_dialogue.Update(dt, in.ActionPressed(Act_Confirm) || in.ActionPressed(Act_Attack),
			in.ActionPressed(Act_MenuUp), in.ActionPressed(Act_MenuDown));
		if (!m_dialogue.Active())
		{
			if (m_bPendingCredits) { m_bPendingCredits = false; SaveProgress(); Go(Screen::Credits); }
			else if (m_bPendingShop) { m_bPendingShop = false; Go(Screen::Shop); }
			else Go(Screen::Playing);
			if (m_ctx.requestSave) { m_ctx.requestSave = false; SaveProgress(); }
		}
		return;

	case Screen::Dead:
		m_fx.Update(dt);
		if (m_fScreenTime > 1.0f && in.ActionPressed(Act_Confirm)) { Respawn(); Go(Screen::Playing); }
		return;

	case Screen::Credits:
		m_ctx.time += dt;
		if (m_fScreenTime > 3.0f && (in.ActionPressed(Act_Confirm) || in.ActionPressed(Act_Back) || m_fScreenTime > 60.0f))
		{
			StartWorld(false);
			Go(Screen::Title);
		}
		return;

	case Screen::Playing:
		UpdatePlaying(dt);
		return;
	}
}

void vn::Game::UpdatePlaying(float dt)
{
	PEInput& in = m_pEngine->Input();
	if (in.ActionPressed(Act_Pause)) { Go(Screen::Paused); return; }
	if (in.ActionPressed(Act_Skills)) { Go(Screen::Skills); return; }

	// developer keys
	if (m_bDevMode && m_ctx.playerEntity.is_alive())
	{
		const Position& p = m_ctx.playerEntity.get<Position>();
		if (in.KeyPressed(VK_F6))
		{
			const EnemyKind kinds[] = { EnemyKind::Goblin, EnemyKind::Goblin, EnemyKind::Skeleton, EnemyKind::Mushroom, EnemyKind::FireDog };
			for (int i = 0; i < 5; ++i)
				SpawnEnemy(*m_pWorld, m_ctx, kinds[i], p.x + std::cos(i * 1.2566f) * 40.0f, p.y + std::sin(i * 1.2566f) * 30.0f);
		}
		if (in.KeyPressed(VK_F7)) { m_ctx.progress.skillPoints += 5; m_ctx.progress.essence += 500; }
		if (in.KeyPressed(VK_F8))
		{
			Progress& prog = m_ctx.progress;
			for (auto& s : prog.shards) s = true;
			prog.flags.insert("met_elder");
			prog.quests[static_cast<size_t>(QuestId::MoonShards)] = QuestState::Active;
			prog.questCount[static_cast<size_t>(QuestId::MoonShards)] = 3;
		}
		if (in.KeyPressed(VK_F9) && !m_map.GateTiles().empty())
		{
			// jump to crater gate
			const auto [gx, gy] = m_map.GateTiles().front();
			const float dx = gx * 16.0f + 8 - m_map.ArenaX(), dy = gy * 16.0f + 8 - m_map.ArenaY();
			const float len = std::max(1.0f, std::hypot(dx, dy));
			Position& pos = m_ctx.playerEntity.get_mut<Position>();
			pos = { gx * 16.0f + 8 + dx / len * 28.0f, gy * 16.0f + 8 + dy / len * 28.0f };
			UpdateCamera(0.0f, true);
		}
		if (in.KeyPressed(VK_F10) && m_focusEnemy.is_alive()) m_focusEnemy.get_mut<Health>().hp = 1.0f;
		if (in.KeyPressed('G') && in.KeyDown(VK_CONTROL)) m_bGodMode = !m_bGodMode;
		if (m_bGodMode) { Health& hp = m_ctx.playerEntity.get_mut<Health>(); hp.hp = hp.max; }
	}

	m_ctx.progress.playSeconds += dt;

	// world aim point
	float mx = 0, my = 0;
	m_pEngine->MouseInFrame(mx, my);
	m_ctx.aimWorldX = m_ctx.camX + mx;
	m_ctx.aimWorldY = m_ctx.camY + my;

	m_ctx.interactHint = std::max(0.0f, m_ctx.interactHint - dt);
	m_ctx.bannerTime = std::max(0.0f, m_ctx.bannerTime - dt);

	// hitstop freezes gameplay
	if (!m_fx.ConsumeHitstop(dt))
	{
		m_ctx.time += dt;
		m_pWorld->progress(dt);
	}
	m_fx.Update(dt);
	UpdateCamera(dt, false);

	if (m_ctx.requestSave) { m_ctx.requestSave = false; SaveProgress(); }
	if (m_ctx.playerDied) { Go(Screen::Dead); return; }

	UpdateStory();
	if (m_screen == Screen::Playing) UpdateInteraction();
}

void vn::Game::UpdateStory()
{
	Progress& prog = m_ctx.progress;

	// elder greets on wake
	if (m_fIntroTimer > 0.0f)
	{
		m_fIntroTimer -= m_ctx.dt;
		if (m_fIntroTimer <= 0.0f && m_dialogue.Start("elder")) { Go(Screen::Dialogue); return; }
	}

	// elder opens seal
	if (!m_map.GateOpen() && prog.Flag("seal_open"))
	{
		m_pEngine->WaitForRenderIdle();
		m_map.SetGateOpen(true);
		m_fx.Shake(8.0f);
		m_sound.Play(Sfx::Slam, 1.0f);
		Banner(m_ctx, "THE SEAL IS BROKEN", "The Cinder Crater lies open to the south-east", 4.0f);
		for (const auto& [tx, ty] : m_map.GateTiles())
		{
			BurstDesc b{}; b.count = 30; b.color = ui::Col(0xb57fd1); b.colorB = ui::Col(0xf4f0e8); b.additive = true; b.emissive = 1;
			b.speedMin = 20; b.speedMax = 80; b.upward = 70; b.gravity = -20; b.lifeMax = 1.4f;
			m_fx.Burst(tx * 16.0f + 8, ty * 16.0f + 8, b);
		}
	}

	// crater wakes ashborn
	if (m_boss.is_alive() && m_ctx.playerEntity.is_alive() && m_map.GateOpen())
	{
		const Position& p = m_ctx.playerEntity.get<Position>();
		const float dx = p.x - m_map.ArenaX(), dy = p.y - m_map.ArenaY();
		if (dx * dx + dy * dy < (m_map.ArenaRadius() - 24) * (m_map.ArenaRadius() - 24))
		{
			Enemy& en = m_boss.get_mut<Enemy>();
			if (en.dormant)
			{
				if (!prog.Flag("arena_taunt") && m_dialogue.Start("arena")) { Go(Screen::Dialogue); return; }
				en.dormant = false;
				en.state = AIState::Chase;
			}
		}
	}

	if (m_ctx.bossDefeated)
	{
		m_ctx.bossDefeated = false;
		Banner(m_ctx, "ASHBORN FALLS", "Return to the Elder Vixen", 5.0f);
		SaveProgress();
	}
}

void vn::Game::UpdateInteraction()
{
	if (!m_ctx.playerEntity.is_alive()) return;
	const Position& pp = m_ctx.playerEntity.get<Position>();

	// nearest interactable
	enum class Target { None, Shrine, Elder, Merchant } target = Target::None;
	float best = 1e9f;
	m_pWorld->each([&](const Position& p, const Shrine&)
	{
		const float d = std::hypot(p.x - pp.x, p.y - pp.y);
		if (d < 28.0f && d < best) { best = d; target = Target::Shrine; }
	});
	m_pWorld->each([&](const Position& p, const Npc& npc)
	{
		const float d = std::hypot(p.x - pp.x, p.y - pp.y);
		if (d < 28.0f && d < best) { best = d; target = npc.kind == NpcKind::Elder ? Target::Elder : Target::Merchant; }
	});
	if (target == Target::None) return;

	const bool pad = m_pEngine->Input().UsingGamepad();
	const std::string key = pad ? "(Y) " : "[E] ";
	m_ctx.interactHint = 0.15f;
	m_ctx.interactText = key + (target == Target::Shrine ? "Rest at the shrine" : target == Target::Elder ? "Speak with the Elder" : "Trade with Barrow");

	if (!m_pEngine->Input().ActionPressed(Act_Interact)) return;
	switch (target)
	{
	case Target::Shrine:
	{
		Progress& prog = m_ctx.progress;
		prog.respawnX = pp.x; prog.respawnY = pp.y; prog.hasRespawn = true;
		RunAction("heal");
		m_sound.Play(Sfx::UiConfirm, 0.8f);
		BurstDesc b{}; b.count = 50; b.color = ui::Col(0x7dd3fc); b.colorB = ui::Col(0xe0f2fe); b.additive = true; b.emissive = 1;
		b.speedMin = 10; b.speedMax = 60; b.upward = 70; b.gravity = -20; b.lifeMax = 1.2f;
		m_fx.Burst(pp.x, pp.y - 20, b);
		SaveProgress();
		Banner(m_ctx, "SHRINE", "Health restored. Your journey is saved.", 2.0f);
		break;
	}
	case Target::Elder:    if (m_dialogue.Start("elder"))    Go(Screen::Dialogue); break;
	case Target::Merchant: if (m_dialogue.Start("merchant")) Go(Screen::Dialogue); break;
	default: break;
	}
}

// game drawing

void vn::Game::OnBuildFrame(PEEngine& engine, PEDrawList& list, float alpha)
{
	const int w = engine.RenderWidth(), h = engine.RenderHeight();

	// pixel snapped camera
	float cx = m_fPrevCamX + (m_fCamX - m_fPrevCamX) * alpha;
	float cy = m_fPrevCamY + (m_fCamY - m_fPrevCamY) * alpha;
	float sx = 0, sy = 0;
	if (m_settings.screenShake) m_fx.ShakeOffset(m_ctx.time, sx, sy);
	cx = std::clamp(cx - w * 0.5f, 0.0f, m_map.PixelWidth() - w) + sx;
	cy = std::clamp(cy - h * 0.5f, 0.0f, m_map.PixelHeight() - h) + sy;
	m_ctx.camX = std::round(cx);
	m_ctx.camY = std::round(cy);

	list.cameraX = m_ctx.camX;
	list.cameraY = m_ctx.camY;
	list.time = m_ctx.time;
	list.clearColor = PackRGBA(8, 7, 12);
	// night lifts per shard
	const float dawn = m_ctx.progress.ShardCount() / 3.0f * 0.06f + (m_ctx.progress.bossDefeated ? 0.08f : 0.0f);
	list.ambient = { 0.20f + dawn, 0.19f + dawn, 0.30f + dawn * 0.5f };
	list.post.dither = m_settings.dither;
	list.post.crt = m_settings.crt;
	list.post.shadows = m_settings.shadows;
	list.post.lift = { 0.015f, 0.0f, 0.04f };
	list.post.gain = { 1.04f, 1.0f, 0.97f };
	list.post.saturation = 1.08f;
	list.post.vignette = 0.42f;
	list.post.bloomThreshold = 0.75f;
	list.post.bloomIntensity = 0.7f;

	DrawWorld(list, alpha);

	switch (m_screen)
	{
	case Screen::Title:    DrawTitle(list); break;
	case Screen::Playing:  DrawHud(list); DrawCursor(list); break;
	case Screen::Dialogue: m_dialogue.Draw(list, engine.Font(), w, h); break;
	case Screen::Paused:
		DrawHud(list);
		list.uiRects.push_back({ 0, 0, static_cast<float>(w), static_cast<float>(h), PackRGBA(0, 0, 0, 120), 50 });
		DrawMenu(list, "PAUSED", { "Resume", "Settings", "Save and quit" }, m_nCursor, 60);
		DrawQuestLog(list, w - 162.0f, 60);
		break;
	case Screen::Settings:
		if (m_settingsReturn == Screen::Paused) DrawHud(list);
		DrawMenu(list, "SETTINGS", SettingsItems(), m_nCursor, 50);
		break;
	case Screen::Skills:  DrawSkills(list); break;
	case Screen::Shop:    DrawShop(list); break;
	case Screen::Credits: DrawCredits(list); break;
	case Screen::Dead:
	{
		DrawHud(list);
		const float t = std::min(m_fScreenTime / 1.0f, 1.0f);
		list.uiRects.push_back({ 0, 0, static_cast<float>(w), static_cast<float>(h), PackRGBA(0, 0, 0, static_cast<uint32_t>(150 * t)), 100 });
		PETextStyle big{}; big.scale = 4; big.align = PETextAlign::Center; big.color = ui::Col(0xc0392b); big.layer = 110;
		engine.Font().Draw(list, "YOU FELL", w * 0.5f, h * 0.38f, big);
		if (m_fScreenTime > 1.0f)
		{
			PETextStyle s{}; s.align = PETextAlign::Center; s.color = ui::Col(0xd6d0c4); s.layer = 110;
			engine.Font().Draw(list, "Press [Enter] / (A) to rise at your last shrine\nA quarter of your essence is lost", w * 0.5f, h * 0.58f, s);
		}
		break;
	}
	}
}

void vn::Game::DrawWorld(PEDrawList& list, float alpha)
{
	const int w = m_pEngine->RenderWidth(), h = m_pEngine->RenderHeight();
	m_map.DrawGround(list, m_ctx.tiles, m_ctx.camX, m_ctx.camY, w, h);
	list.shadowGrid = m_map.ShadowGrid();

	// culled static props
	for (const Prop& p : m_map.Props())
	{
		if (p.kind != PropKind::Tree && p.kind != PropKind::Rock) continue;
		const PEImage* img = p.kind == PropKind::Tree ? m_ctx.trees[p.variant % 3] : m_ctx.rocks[p.variant % 3];
		if (!img) continue;
		const float x = p.x - img->Width() * 0.5f, y = p.y - img->Height() + 2;
		if (x > m_ctx.camX + w || x + img->Width() < m_ctx.camX || y > m_ctx.camY + h || y + img->Height() < m_ctx.camY) continue;
		PESpriteCmd s{};
		s.image = img; s.srcW = static_cast<int16_t>(img->Width()); s.srcH = static_cast<int16_t>(img->Height());
		s.x = x; s.y = y; s.layer = 1; s.sortY = p.y; s.tint = m_ctx.propTint;
		list.worldSprites.push_back(s);
	}

	// sealed rune gate
	if (!m_map.GateOpen() && m_ctx.gateRune)
		for (const auto& [tx, ty] : m_map.GateTiles())
		{
			const float x = tx * 16.0f, y = ty * 16.0f;
			if (x > m_ctx.camX + w || x + 16 < m_ctx.camX || y > m_ctx.camY + h || y + 32 < m_ctx.camY - 16) continue;
			PESpriteCmd s{};
			s.image = m_ctx.gateRune; s.srcW = 16; s.srcH = 32;
			s.x = x; s.y = y - 16 + std::sin(m_ctx.time * 2.0f + tx) * 1.0f;
			s.layer = 1; s.sortY = y + 16; s.flags = SpriteFlag_Unlit; s.emissive = 0.8f;
			list.worldSprites.push_back(s);
			PELightCmd l{}; l.x = x + 8; l.y = y + 4; l.radius = 40; l.intensity = 0.6f; l.color = { 0.7f, 0.4f, 1.0f }; l.castShadows = false; l.flicker = 0.2f;
			list.lights.push_back(l);
		}

	ExtractRenderables(*m_pWorld, m_ctx, list, alpha);
	m_fx.Draw(list, m_ctx.pixel, m_pEngine->Font(), alpha);
}
