// vulpes noctis mit license
// screens and hud

#include "game.h"

#include <algorithm>
#include <cmath>
#include <format>

#include "core/actions.h"
#include "ecs/systems.h"
#include "game_ui_shared.h"

using namespace pixel_engine;
using vn::ui::Col;

namespace
{
	void Panel(PEDrawList& list, float x, float y, float w, float h, uint8_t layer)
	{
		list.uiRects.push_back({ x - 2, y - 2, w + 4, h + 4, Col(0x0c0a12, 240), layer });
		list.uiRects.push_back({ x, y, w, h, Col(0x1b1726, 240), static_cast<uint8_t>(layer + 1) });
		list.uiRects.push_back({ x, y, w, 1, Col(0x8a4fa3), static_cast<uint8_t>(layer + 2) });
	}

	void Icon(PEDrawList& list, const PEImage* img, float x, float y, float size, uint8_t layer, PEPixel tint = 0xFFFFFFFFu)
	{
		if (!img) return;
		PESpriteCmd s{};
		s.image = img; s.srcW = static_cast<int16_t>(img->Width()); s.srcH = static_cast<int16_t>(img->Height());
		s.scale = size / std::max(img->Width(), img->Height());
		s.x = x; s.y = y; s.layer = layer; s.flags = SpriteFlag_Unlit; s.tint = tint;
		list.uiSprites.push_back(s);
	}
}

void vn::Game::Bar(PEDrawList& list, float x, float y, float w, float h, float t, PEPixel fill, PEPixel back)
{
	t = std::clamp(t, 0.0f, 1.0f);
	list.uiRects.push_back({ x - 1, y - 1, w + 2, h + 2, PackRGBA(10, 8, 14, 230), 10 });
	list.uiRects.push_back({ x, y, w, h, back, 11 });
	list.uiRects.push_back({ x, y, std::round(w * t), h, fill, 12 });
	list.uiRects.push_back({ x, y, std::round(w * t), 1, PackRGBA(255, 255, 255, 60), 13 }); // bar shine
}

// hud drawing

void vn::Game::DrawHud(PEDrawList& list)
{
	const flecs::entity p = m_ctx.playerEntity;
	if (!p.is_alive()) return;
	const Health& hp = p.get<Health>();
	const Player& pl = p.get<Player>();
	const Progress& prog = m_ctx.progress;
	const PEFont& font = m_pEngine->Font();
	const int w = m_pEngine->RenderWidth(), h = m_pEngine->RenderHeight();
	const float x0 = m_pEngine->ProfilerVisible() ? 210.0f : 8.0f;

	PETextStyle txt{}; txt.color = Col(0xd6d0c4); txt.layer = 20;
	Bar(list, x0, 8, 90, 6, hp.hp / hp.max, Col(0xc0392b), Col(0x3b1418));
	Bar(list, x0, 17, 70, 3, pl.stamina / pl.maxStamina, Col(0xd4b84a), Col(0x2e2812));
	Bar(list, x0, 23, 70, 3, pl.mana / pl.maxMana, Col(0x6d5bd0), Col(0x1c1838));
	font.Draw(list, std::format("{}/{}", static_cast<int>(std::ceil(std::max(hp.hp, 0.0f))), static_cast<int>(hp.max)), x0 + 95, 8, txt);

	// potions and shards
	Icon(list, m_ctx.potionIcon, x0 - 2, 29, 16, 20);
	font.Draw(list, std::format("x{}", prog.potions), x0 + 14, 34, txt);
	for (int i = 0; i < 3; ++i)
		Icon(list, m_ctx.shardIcon, x0 + 36 + i * 14, 30, 12, 20, prog.shards[i] ? 0xFFFFFFFFu : PackRGBA(40, 40, 55, 200));

	// level and xp
	Bar(list, w * 0.5f - 80, h - 9.0f, 160, 3, static_cast<float>(prog.xp) / prog.xpToNext, Col(0x7dd3fc), Col(0x13222b));
	PETextStyle lvl = txt; lvl.align = PETextAlign::Center;
	font.Draw(list, std::format("LV {}{}", prog.level, prog.skillPoints ? std::format("   +{} skill points [TAB]", prog.skillPoints) : ""), w * 0.5f, h - 19.0f, lvl);

	// guardian or boss bar
	m_focusEnemy = {};
	const Position& pp = p.get<Position>();
	float best = 220.0f;
	m_pWorld->each([&](flecs::entity e, const Enemy& en, const Position& ep)
	{
		if (!en.title || en.dormant || e.has<Dead>()) return;
		if (en.state == AIState::Idle || en.state == AIState::Wander) return;
		const float d = std::hypot(ep.x - pp.x, ep.y - pp.y);
		if (d < best) { best = d; m_focusEnemy = e; }
	});
	m_fBossBar = m_focusEnemy ? std::min(1.0f, m_fBossBar + 0.05f) : std::max(0.0f, m_fBossBar - 0.05f);
	if (m_focusEnemy && m_fBossBar > 0.0f)
	{
		const Health& bh = m_focusEnemy.get<Health>();
		PETextStyle bt = txt; bt.align = PETextAlign::Center; bt.color = Col(0xff7b5a);
		font.Draw(list, m_focusEnemy.get<Enemy>().title, w * 0.5f, 30, bt);
		Bar(list, w * 0.5f - 120, 40, 240, 5, bh.hp / bh.max, Col(0xc0392b), Col(0x2a0f12));
	}

	// quest tracker
	PETextStyle k = txt; k.align = PETextAlign::Right;
	font.Draw(list, std::format("Essence {}", prog.essence), w - 8.0f, 8, k);
	PETextStyle q = k; q.color = Col(0x9b8fb5);
	float qy = 22;
	for (size_t i = 0; i < prog.quests.size(); ++i)
	{
		const QuestState s = prog.quests[i];
		if (s != QuestState::Active && s != QuestState::ReadyToTurnIn) continue;
		const QuestDef& d = GetQuest(static_cast<QuestId>(i));
		const std::string line = s == QuestState::ReadyToTurnIn ? std::format("{} - return to the Elder", d.title)
			: std::format("{} {}/{}", d.title, std::min(prog.questCount[i], d.target), d.target);
		font.Draw(list, line, w - 8.0f, qy, q);
		qy += 10;
	}
	if (prog.ShardCount() == 3 && !prog.Flag("seal_open"))
	{
		PETextStyle hint = k; hint.color = Col(0x8fb8d8);
		font.Draw(list, "Bring the shards to the Elder", w - 8.0f, qy, hint);
	}

	if (m_ctx.interactHint > 0.0f)
	{
		PETextStyle s = txt; s.align = PETextAlign::Center; s.color = Col(0x7dd3fc);
		font.Draw(list, m_ctx.interactText, w * 0.5f, h * 0.70f, s);
	}
	if (m_ctx.bannerTime > 0.0f)
	{
		const float a = std::min(1.0f, m_ctx.bannerTime * 2.0f);
		const uint32_t alpha = static_cast<uint32_t>(a * 255);
		PETextStyle s{}; s.scale = 2; s.align = PETextAlign::Center; s.color = PackRGBA(125 * alpha / 255, 211 * alpha / 255, 252 * alpha / 255, alpha); s.layer = 30;
		s.shadow = PackRGBA(0, 0, 0, alpha * 3 / 4);
		font.Draw(list, m_ctx.banner, w * 0.5f, h * 0.22f, s);
		if (!m_ctx.bannerSub.empty())
		{
			PETextStyle sub{}; sub.align = PETextAlign::Center; sub.layer = 30;
			sub.color = PackRGBA(214 * alpha / 255, 208 * alpha / 255, 196 * alpha / 255, alpha); sub.shadow = s.shadow;
			font.Draw(list, m_ctx.bannerSub, w * 0.5f, h * 0.22f + 20, sub);
		}
	}
}

void vn::Game::DrawCursor(PEDrawList& list)
{
	if (m_pEngine->Input().UsingGamepad()) { m_pEngine->Window().SetCursorVisible(false); return; }
	float mx, my;
	if (!m_pEngine->MouseInFrame(mx, my)) { m_pEngine->Window().SetCursorVisible(true); return; }
	m_pEngine->Window().SetCursorVisible(false);
	const float x = std::floor(mx), y = std::floor(my);
	const PEPixel c = Col(0xf4e9d8), d = PackRGBA(0, 0, 0, 200);
	list.uiRects.push_back({ x - 4, y - 1, 9, 3, d, 240 });
	list.uiRects.push_back({ x - 1, y - 4, 3, 9, d, 240 });
	list.uiRects.push_back({ x - 3, y, 7, 1, c, 241 });
	list.uiRects.push_back({ x, y - 3, 1, 7, c, 241 });
}

// title and menus

void vn::Game::DrawTitle(PEDrawList& list)
{
	m_pEngine->Window().SetCursorVisible(true);
	const int w = m_pEngine->RenderWidth(), h = m_pEngine->RenderHeight();
	const PEFont& font = m_pEngine->Font();
	list.uiRects.push_back({ 0, 0, static_cast<float>(w), static_cast<float>(h), PackRGBA(4, 3, 10, 110), 1 });

	const float bob = std::sin(m_ctx.time * 1.3f) * 2.0f;
	PETextStyle logo{}; logo.scale = 5; logo.align = PETextAlign::Center; logo.color = Col(0xe8dcc8); logo.shadow = Col(0x4c1d95); logo.layer = 50;
	font.Draw(list, "VULPES NOCTIS", w * 0.5f, 40 + bob, logo);
	PETextStyle sub{}; sub.align = PETextAlign::Center; sub.color = Col(0x9b8fb5); sub.layer = 50;
	font.Draw(list, "a tale of the fox of the night", w * 0.5f, 84 + bob, sub);

	std::vector<std::string> items;
	if (m_bHasSave) items.push_back("Continue");
	items.push_back(m_bHasSave ? "New journey" : "Begin");
	items.push_back("Settings");
	items.push_back("Quit");
	DrawMenu(list, "", items, m_nCursor, 116);

	PETextStyle foot{}; foot.align = PETextAlign::Center; foot.color = Col(0x5f5875); foot.layer = 50;
	font.Draw(list, "WASD move  LMB attack  RMB cast  SPACE dash\nQ potion  E interact  TAB skills  ESC pause", w * 0.5f, h - 24.0f, foot);
}

void vn::Game::DrawMenu(PEDrawList& list, const std::string& title, const std::vector<std::string>& items, int cursor, float y)
{
	const int w = m_pEngine->RenderWidth();
	const PEFont& font = m_pEngine->Font();
	float panelW = 0;
	for (const auto& s : items) panelW = std::max(panelW, static_cast<float>(font.Measure(s, 1)));
	panelW = std::max(panelW + 40.0f, 150.0f);
	const float lineH = 14.0f;
	const float panelH = items.size() * lineH + (title.empty() ? 12.0f : 32.0f);
	const float px = w * 0.5f - panelW * 0.5f;
	Panel(list, px, y, panelW, panelH, 60);

	float ty = y + 8;
	if (!title.empty())
	{
		PETextStyle t{}; t.scale = 2; t.align = PETextAlign::Center; t.color = Col(0xe8dcc8); t.layer = 70;
		font.Draw(list, title, w * 0.5f, ty, t);
		ty += 22;
	}
	for (int i = 0; i < static_cast<int>(items.size()); ++i)
	{
		const bool sel = i == cursor;
		if (sel) list.uiRects.push_back({ px + 6, ty - 3, panelW - 12, lineH - 1, Col(0x6d5bd0, 120), 63 });
		PETextStyle s{}; s.align = PETextAlign::Center; s.layer = 70;
		s.color = sel ? Col(0xffffff) : Col(0x9b8fb5);
		font.Draw(list, sel ? "> " + items[i] + " <" : items[i], w * 0.5f, ty, s);
		ty += lineH;
	}
}

std::vector<std::string> vn::Game::SettingsItems() const
{
	std::vector<std::string> items;
	for (const auto& t : ui::kToggles) items.push_back(std::format("{:<14}{:>6}", t.label, (m_settings.*t.field) ? "ON" : "OFF"));
	auto slider = [](int v) { return std::string(static_cast<size_t>(v), '|') + std::string(static_cast<size_t>(10 - v), '.'); };
	items.push_back(std::format("{:<8}{:>12}", "Music", slider(m_settings.musicVolume)));
	items.push_back(std::format("{:<8}{:>12}", "Effects", slider(m_settings.sfxVolume)));
	items.push_back("Back");
	return items;
}

void vn::Game::UpdateSettings()
{
	PEInput& in = m_pEngine->Input();
	UpdateMenu(ui::kSettingsCount, m_nCursor);
	const bool left = in.ActionPressed(Act_MenuLeft), right = in.ActionPressed(Act_MenuRight), ok = in.ActionPressed(Act_Confirm);
	if (m_nCursor < ui::kToggleCount && (ok || left || right))
	{
		bool& v = m_settings.*ui::kToggles[m_nCursor].field;
		v = !v;
		ApplySettings();
	}
	else if (m_nCursor == ui::kToggleCount || m_nCursor == ui::kToggleCount + 1)
	{
		int& v = m_nCursor == ui::kToggleCount ? m_settings.musicVolume : m_settings.sfxVolume;
		const int before = v;
		if (left)  v = std::max(0, v - 1);
		if (right || ok) v = ok && v == 10 ? 0 : std::min(10, v + 1);
		if (v != before) { ApplySettings(); m_sound.Play(Sfx::UiMove, 0.6f); }
	}
	else if ((ok && m_nCursor == ui::kSettingsCount - 1) || in.ActionPressed(Act_Back))
	{
		const Screen back = m_settingsReturn;
		Go(back);
		m_nCursor = back == Screen::Title ? (m_bHasSave ? 2 : 1) : 1;
	}
}

// skill tree

void vn::Game::UpdateSkills()
{
	PEInput& in = m_pEngine->Input();
	if (in.ActionPressed(Act_Skills) || in.ActionPressed(Act_Back) || in.ActionPressed(Act_Pause)) { Go(Screen::Playing); return; }
	const int before = m_nSkillCol * 10 + m_nSkillRow;
	if (in.ActionPressed(Act_MenuLeft))  m_nSkillCol = (m_nSkillCol + 2) % 3;
	if (in.ActionPressed(Act_MenuRight)) m_nSkillCol = (m_nSkillCol + 1) % 3;
	if (in.ActionPressed(Act_MenuUp))    m_nSkillRow = std::max(0, m_nSkillRow - 1);
	if (in.ActionPressed(Act_MenuDown))  m_nSkillRow = std::min(4, m_nSkillRow + 1);
	if (before != m_nSkillCol * 10 + m_nSkillRow) m_sound.Play(Sfx::UiMove, 0.5f);

	if (in.ActionPressed(Act_Confirm) || in.ActionPressed(Act_Attack))
	{
		const Skill s = static_cast<Skill>(m_nSkillCol * 5 + m_nSkillRow);
		if (m_ctx.progress.Learn(s))
		{
			m_sound.Play(Sfx::UiConfirm, 0.9f);
			if (m_ctx.playerEntity.is_alive())
			{
				const Position& p = m_ctx.playerEntity.get<Position>();
				BurstDesc b{}; b.count = 30; b.color = Col(0xb57fd1); b.colorB = Col(0xffffff); b.additive = true; b.emissive = 1;
				b.speedMin = 20; b.speedMax = 70; b.upward = 60; b.gravity = 20; b.lifeMax = 0.8f;
				m_fx.Burst(p.x, p.y - 14, b);
			}
		}
		else m_sound.Play(Sfx::UiMove, 0.3f);
	}
	m_fx.Update(m_ctx.dt);
}

void vn::Game::DrawSkills(PEDrawList& list)
{
	const int w = m_pEngine->RenderWidth(), h = m_pEngine->RenderHeight();
	const PEFont& font = m_pEngine->Font();
	const Progress& prog = m_ctx.progress;
	list.uiRects.push_back({ 0, 0, static_cast<float>(w), static_cast<float>(h), PackRGBA(4, 3, 10, 200), 40 });

	PETextStyle title{}; title.scale = 2; title.align = PETextAlign::Center; title.color = Col(0xe8dcc8); title.layer = 70;
	font.Draw(list, "MOONLIGHT PATHS", w * 0.5f, 14, title);
	PETextStyle pts{}; pts.align = PETextAlign::Center; pts.layer = 70; pts.color = prog.skillPoints ? Col(0xf2d27a) : Col(0x7c7590);
	font.Draw(list, std::format("Skill points: {}", prog.skillPoints), w * 0.5f, 36, pts);

	const PEPixel branchColor[3] = { Col(0xe06a2a), Col(0xb57fd1), Col(0x3fa7a0) };
	const float colW = std::floor((w - 24.0f) / 3.0f), nodeH = 30, top = 52;
	const float left = w * 0.5f - colW * 1.5f;
	for (int c = 0; c < 3; ++c)
	{
		const float cx = left + c * colW;
		PETextStyle bt{}; bt.align = PETextAlign::Center; bt.layer = 70; bt.color = branchColor[c];
		font.Draw(list, BranchName(static_cast<Branch>(c)), cx + colW * 0.5f, top, bt);
		for (int r = 0; r < 5; ++r)
		{
			const Skill s = static_cast<Skill>(c * 5 + r);
			const SkillDef& d = GetSkill(s);
			const bool learned = prog.Has(s), canLearn = prog.CanLearn(s);
			const bool sel = c == m_nSkillCol && r == m_nSkillRow;
			const float nx = cx + 12, ny = top + 14 + r * nodeH, nw = colW - 24, nh = nodeH - 8;

			// connector to tier above
			if (r > 0) list.uiRects.push_back({ nx + nw * 0.5f - 1, ny - 8, 2, 8, learned ? branchColor[c] : Col(0x3f3750), 60 });
			const PEPixel frame = sel ? Col(0xffffff) : (learned ? branchColor[c] : (canLearn ? Col(0x8a4fa3) : Col(0x3f3750)));
			list.uiRects.push_back({ nx - 1, ny - 1, nw + 2, nh + 2, frame, 60 });
			list.uiRects.push_back({ nx, ny, nw, nh, learned ? Col(0x2b2535) : Col(0x1a1624), 61 });
			if (learned) list.uiRects.push_back({ nx, ny, 3, nh, branchColor[c], 62 });

			// icon and name
			const PEImage* icon = m_ctx.skillIcons[static_cast<size_t>(s)];
			Icon(list, icon, nx + 3, ny + (nh - 16) * 0.5f, 16, 70, learned ? 0xFFFFFFFFu : (canLearn ? PackRGBA(190, 190, 200, 255) : PackRGBA(70, 70, 85, 255)));
			PETextStyle nt{}; nt.align = PETextAlign::Center; nt.layer = 70;
			nt.color = learned ? Col(0xf4f0e8) : (canLearn ? Col(0xd8d2e0) : Col(0x5a506e));
			font.Draw(list, d.name, nx + 10 + nw * 0.5f, ny + nh * 0.5f - 3, nt);
		}
	}

	// selected node description
	const Skill s = static_cast<Skill>(m_nSkillCol * 5 + m_nSkillRow);
	const SkillDef& d = GetSkill(s);
	Panel(list, 12, h - 40.0f, w - 24.0f, 30, 70);
	PETextStyle dn{}; dn.layer = 80; dn.color = branchColor[m_nSkillCol];
	font.Draw(list, d.name, 20, h - 36.0f, dn);
	PETextStyle dd{}; dd.layer = 80; dd.color = Col(0xd8d2e0);
	const std::string state = prog.Has(s) ? "  (learned)" : (prog.CanLearn(s) ? "  [Enter] learn" : (prog.skillPoints ? "  (learn the skill above first)" : "  (no skill points)"));
	font.Draw(list, d.description + state, 20, h - 25.0f, dd);
}

// shop screen

void vn::Game::UpdateShop()
{
	PEInput& in = m_pEngine->Input();
	UpdateMenu(static_cast<int>(ui::ShopItem::Count), m_nCursor);
	if (in.ActionPressed(Act_Back) || in.ActionPressed(Act_Pause)) { Go(Screen::Playing); return; }
	if (!in.ActionPressed(Act_Confirm)) return;

	Progress& p = m_ctx.progress;
	const auto item = static_cast<ui::ShopItem>(m_nCursor);
	if (item == ui::ShopItem::Leave) { Go(Screen::Playing); return; }
	const int price = ui::kShop[m_nCursor].price;
	bool ok = p.essence >= price;
	switch (item)
	{
	case ui::ShopItem::Potion:    ok = ok && p.potions < p.maxPotions;   if (ok) ++p.potions; break;
	case ui::ShopItem::Satchel:   ok = ok && p.maxPotions < 6;           if (ok) ++p.maxPotions; break;
	case ui::ShopItem::Heartwood: ok = ok && p.shopHpBought < 3;         if (ok) { ++p.shopHpBought; p.maxHp += 2; } break;
	case ui::ShopItem::Moonwater: ok = ok && p.shopManaBought < 3;       if (ok) { ++p.shopManaBought; p.maxMana += 10; } break;
	default: break;
	}
	if (ok) { p.essence -= price; m_sound.Play(Sfx::Pickup, 0.9f); m_ctx.requestSave = true; }
	else m_sound.Play(Sfx::Hurt, 0.3f);
}

void vn::Game::DrawShop(PEDrawList& list)
{
	const int w = m_pEngine->RenderWidth();
	const PEFont& font = m_pEngine->Font();
	const Progress& p = m_ctx.progress;
	DrawHud(list);

	const float pw = 300, px = w * 0.5f - pw * 0.5f, py = 50;
	Panel(list, px, py, pw, 150, 60);
	PETextStyle t{}; t.scale = 2; t.align = PETextAlign::Center; t.color = Col(0xe0b07a); t.layer = 70;
	font.Draw(list, "BARROW'S WARES", w * 0.5f, py + 8, t);
	PETextStyle e{}; e.align = PETextAlign::Center; e.color = Col(0xf2d27a); e.layer = 70;
	font.Draw(list, std::format("Your essence: {}", p.essence), w * 0.5f, py + 28, e);

	for (int i = 0; i < static_cast<int>(ui::ShopItem::Count); ++i)
	{
		const auto& item = ui::kShop[i];
		const bool sel = i == m_nCursor;
		const float y = py + 44 + i * 14.0f;
		if (sel) list.uiRects.push_back({ px + 6, y - 3, pw - 12, 13, Col(0x6d5bd0, 120), 63 });
		PETextStyle s{}; s.layer = 70; s.color = sel ? Col(0xffffff) : Col(0x9b8fb5);
		font.Draw(list, item.name, px + 14, y, s);
		if (item.price > 0)
		{
			PETextStyle pr = s; pr.align = PETextAlign::Right; pr.color = p.essence >= item.price ? Col(0xf2d27a) : Col(0x7a2418);
			font.Draw(list, std::to_string(item.price), px + pw - 14, y, pr);
		}
	}
	PETextStyle d{}; d.align = PETextAlign::Center; d.layer = 70; d.color = Col(0xa8a2b8);
	font.Draw(list, ui::kShop[m_nCursor].description, w * 0.5f, py + 128, d);
}

// quest log and credits

void vn::Game::DrawQuestLog(PEDrawList& list, float x, float y)
{
	const PEFont& font = m_pEngine->Font();
	const Progress& p = m_ctx.progress;
	Panel(list, x, y, 150, 120, 60);
	PETextStyle t{}; t.layer = 70; t.color = Col(0xe8dcc8);
	font.Draw(list, "JOURNAL", x + 8, y + 6, t);
	float ty = y + 20;
	for (size_t i = 0; i < p.quests.size(); ++i)
	{
		const QuestState s = p.quests[i];
		if (s == QuestState::Unknown) continue;
		const QuestDef& d = GetQuest(static_cast<QuestId>(i));
		PETextStyle n{}; n.layer = 70; n.color = s == QuestState::Done ? Col(0x5a506e) : Col(0xd8d2e0);
		font.Draw(list, d.title, x + 8, ty, n);
		PETextStyle o{}; o.layer = 70; o.color = s == QuestState::Done ? Col(0x5a506e) : Col(0x9b8fb5);
		const std::string line = s == QuestState::Done ? "Complete" : s == QuestState::ReadyToTurnIn ? "Return to the Elder"
			: std::format("{} {}/{}", d.objective, std::min(p.questCount[i], d.target), d.target);
		font.Draw(list, line.substr(0, 23), x + 8, ty + 9, o);
		ty += 24;
	}
	PETextStyle st{}; st.layer = 70; st.color = Col(0x7c7590);
	const int mins = static_cast<int>(p.playSeconds / 60.0);
	font.Draw(list, std::format("Slain {}  Time {}:{:02}", p.kills, mins / 60, mins % 60), x + 8, y + 108, st);
}

void vn::Game::DrawCredits(PEDrawList& list)
{
	const int w = m_pEngine->RenderWidth(), h = m_pEngine->RenderHeight();
	const PEFont& font = m_pEngine->Font();
	list.uiRects.push_back({ 0, 0, static_cast<float>(w), static_cast<float>(h), PackRGBA(4, 3, 10, 235), 40 });

	const bool sky = m_ctx.progress.Flag("ending_sky");
	const char* lines[] =
	{
		"VULPES NOCTIS", "",
		sky ? "The moon was returned to the sky." : "The moon found a new keeper.",
		"", "", "A game by", "Niffoxic", "",
		"Engine, renderer and game", "Niffoxic", "",
		"Every pixel drawn on the CPU", "PixelFox engine - C++20", "",
		"Art and audio", "generated locally with open models", "(Qwen-Image, ACE-Step)", "",
		"Thank you for playing.",
	};
	const float scroll = h + 10 - m_fScreenTime * 22.0f;
	float y = scroll;
	for (size_t i = 0; i < std::size(lines); ++i)
	{
		PETextStyle s{}; s.align = PETextAlign::Center; s.layer = 70;
		s.scale = i == 0 ? 3 : 1;
		s.color = i == 0 ? Col(0xe8dcc8) : (i % 3 == 0 ? Col(0x8fb8d8) : Col(0xa8a2b8));
		font.Draw(list, lines[i], w * 0.5f, y, s);
		y += i == 0 ? 30.0f : 14.0f;
	}
	if (m_fScreenTime > 3.0f)
	{
		PETextStyle s{}; s.align = PETextAlign::Right; s.layer = 70; s.color = Col(0x5f5875);
		font.Draw(list, "[Enter] title", w - 8.0f, h - 14.0f, s);
	}
}
