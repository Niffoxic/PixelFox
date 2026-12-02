// vulpes noctis mit license
#include "dialogue.h"

#include <algorithm>
#include <fstream>

#include <nlohmann/json.hpp>

#include "core/assets.h"
#include "core/event_log.h"

using namespace pixel_engine;

namespace
{
	constexpr float kCharsPerSecond = 55.0f;
	constexpr int   kBoxH = 74;
	constexpr int   kWrap = 60; // chars per line

	PEPixel FromHex(const std::string& hex)
	{
		const uint32_t v = static_cast<uint32_t>(std::strtoul(hex.c_str(), nullptr, 16));
		return PackRGBA((v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF);
	}

	// greedy word wrap
	std::string Wrap(const std::string& text, size_t width)
	{
		std::string out, line, word;
		auto flushWord = [&]()
		{
			if (word.empty()) return;
			if (!line.empty() && line.size() + 1 + word.size() > width) { out += line + "\n"; line.clear(); }
			line += (line.empty() ? "" : " ") + word;
			word.clear();
		};
		for (char c : text)
		{
			if (c == ' ') flushWord();
			else if (c == '\n') { flushWord(); out += line + "\n"; line.clear(); }
			else word += c;
		}
		flushWord();
		return out + line;
	}
}

bool vn::Dialogue::Load(const std::string& path, Assets& assets)
{
	std::ifstream in(path);
	if (!in) return false;
	nlohmann::json j;
	try { in >> j; }
	catch (const std::exception& ex) { EventLog("dialogue: parse error {}", ex.what()); return false; }

	for (const auto& [id, s] : j["speakers"].items())
	{
		Speaker sp{};
		sp.name  = s.value("name", "");
		sp.color = FromHex(s.value("color", "ffffff"));
		const std::string portrait = s.value("portrait", "");
		if (!portrait.empty())
		{
			sp.portrait = assets.Find(portrait);
			if (!sp.portrait) sp.portrait = assets.Image(portrait + ".png", true);
		}
		m_speakers[id] = sp;
	}

	for (const auto& [id, n] : j["nodes"].items())
	{
		Node node{};
		node.speaker = n.value("speaker", "narrator");
		node.text    = n.value("text", "");
		node.next    = n.value("next", "");
		if (n.contains("do")) for (const auto& a : n["do"]) node.actions.push_back(a.get<std::string>());
		if (n.contains("choices"))
			for (const auto& c : n["choices"])
			{
				Choice ch{};
				ch.text = c.value("text", "");
				ch.next = c.value("next", "");
				ch.condition = c.value("if", "");
				if (c.contains("do")) for (const auto& a : c["do"]) ch.actions.push_back(a.get<std::string>());
				node.choices.push_back(std::move(ch));
			}
		m_nodes[id] = std::move(node);
	}

	for (const auto& [group, list] : j["entries"].items())
		for (const auto& e : list)
			m_entries[group].push_back({ e.value("if", ""), e.value("node", "") });
	return true;
}

std::vector<std::string> vn::Dialogue::BrokenLinks() const
{
	std::vector<std::string> broken;
	auto check = [&](const std::string& from, const std::string& to)
	{
		if (!to.empty() && !m_nodes.contains(to)) broken.push_back(from + " -> " + to);
	};
	for (const auto& [id, n] : m_nodes)
	{
		check(id, n.next);
		for (const auto& c : n.choices) check(id, c.next);
		if (!m_speakers.contains(n.speaker)) broken.push_back(id + " speaker " + n.speaker);
	}
	for (const auto& [g, list] : m_entries)
		for (const auto& e : list) check("entry " + g, e.node);
	return broken;
}

bool vn::Dialogue::Check(const std::string& condition) const
{
	return condition.empty() || (m_cond && m_cond(condition));
}

bool vn::Dialogue::Start(const std::string& entry)
{
	const auto it = m_entries.find(entry);
	if (it == m_entries.end()) return false;
	for (const Entry& e : it->second)
		if (Check(e.condition)) return StartNode(e.node);
	return false;
}

bool vn::Dialogue::StartNode(const std::string& node)
{
	if (!m_nodes.contains(node)) return false;
	EventLog("dialogue: {}", node);
	Enter(node);
	return true;
}

void vn::Dialogue::Enter(const std::string& id)
{
	m_current = id;
	const Node& n = m_nodes.at(id);
	m_text = Wrap(m_sub ? m_sub(n.text) : n.text, kWrap);
	m_fReveal = 0.0f;
	m_nChoice = 0;
	for (const auto& a : n.actions) if (m_act) m_act(a);
}

void vn::Dialogue::Finish(const std::string& next)
{
	if (next.empty() || !m_nodes.contains(next)) { m_current.clear(); return; }
	Enter(next);
}

std::vector<const vn::Dialogue::Choice*> vn::Dialogue::VisibleChoices() const
{
	std::vector<const Choice*> out;
	if (m_current.empty()) return out;
	for (const Choice& c : m_nodes.at(m_current).choices)
		if (Check(c.condition)) out.push_back(&c);
	return out;
}

void vn::Dialogue::Update(float dt, bool confirm, bool up, bool down)
{
	if (!Active()) return;
	const bool revealing = m_fReveal < static_cast<float>(m_text.size());
	m_fReveal += kCharsPerSecond * dt;

	if (confirm && revealing) { m_fReveal = static_cast<float>(m_text.size()); return; } // skip typewriter

	const auto choices = VisibleChoices();
	if (!choices.empty() && !revealing)
	{
		const int n = static_cast<int>(choices.size());
		if (up)   m_nChoice = (m_nChoice + n - 1) % n;
		if (down) m_nChoice = (m_nChoice + 1) % n;
		if (confirm)
		{
			const Choice* c = choices[std::clamp(m_nChoice, 0, n - 1)];
			const std::string next = c->next;
			const std::vector<std::string> actions = c->actions;
			for (const auto& a : actions) if (m_act) m_act(a);
			Finish(next);
		}
		return;
	}
	if (confirm && !revealing) Finish(m_nodes.at(m_current).next);
}

void vn::Dialogue::Draw(PEDrawList& list, const PEFont& font, int w, int h) const
{
	if (!Active()) return;
	const Node& n = m_nodes.at(m_current);
	const auto sp = m_speakers.find(n.speaker);
	const Speaker* speaker = sp == m_speakers.end() ? nullptr : &sp->second;

	const float x = 12, y = static_cast<float>(h - kBoxH - 10), bw = static_cast<float>(w - 24);
	list.uiRects.push_back({ x - 2, y - 2, bw + 4, kBoxH + 4.0f, PackRGBA(8, 6, 12, 245), 180 });
	list.uiRects.push_back({ x, y, bw, static_cast<float>(kBoxH), PackRGBA(27, 23, 38, 240), 181 });
	list.uiRects.push_back({ x, y, bw, 1, PackRGBA(138, 79, 163), 182 });

	float tx = x + 8;
	if (speaker && speaker->portrait)
	{
		// portrait frame
		const PEImage* p = speaker->portrait;
		const float scale = std::min(1.0f, (kBoxH - 10.0f) / p->Height());
		list.uiRects.push_back({ x + 5, y + 5, p->Width() * scale + 2, p->Height() * scale + 2, PackRGBA(13, 11, 18, 255), 183 });
		PESpriteCmd s{};
		s.image = p; s.srcW = static_cast<int16_t>(p->Width()); s.srcH = static_cast<int16_t>(p->Height());
		s.x = x + 6; s.y = y + 6; s.scale = scale; s.layer = 184; s.flags = SpriteFlag_Unlit;
		list.uiSprites.push_back(s);
		tx = x + 14 + p->Width() * scale;
	}

	PETextStyle name{}; name.layer = 185; name.color = speaker ? speaker->color : 0xFFFFFFFFu;
	if (speaker && !speaker->name.empty()) font.Draw(list, speaker->name, tx, y + 6, name);

	PETextStyle body{}; body.layer = 185; body.color = PackRGBA(232, 226, 214);
	const size_t shown = std::min(m_text.size(), static_cast<size_t>(m_fReveal));
	font.Draw(list, std::string_view(m_text).substr(0, shown), tx, y + (speaker && !speaker->name.empty() ? 18.0f : 8.0f), body);

	const auto choices = VisibleChoices();
	if (shown >= m_text.size())
	{
		if (!choices.empty())
		{
			// choices above box
			const float cy = y - 6 - choices.size() * 12.0f;
			float cw = 0;
			for (const Choice* c : choices) cw = std::max(cw, static_cast<float>(font.Measure(c->text)) + 24);
			const float cx = x + bw - cw;
			list.uiRects.push_back({ cx - 2, cy - 4, cw + 4, choices.size() * 12.0f + 6, PackRGBA(13, 11, 18, 240), 186 });
			for (size_t i = 0; i < choices.size(); ++i)
			{
				const bool sel = static_cast<int>(i) == m_nChoice;
				PETextStyle cs{}; cs.layer = 187; cs.color = sel ? PackRGBA(255, 255, 255) : PackRGBA(155, 143, 181);
				if (sel) list.uiRects.push_back({ cx, cy - 2 + i * 12.0f, cw, 11, PackRGBA(109, 91, 208, 130), 186 });
				font.Draw(list, (sel ? "> " : "  ") + choices[i]->text, cx + 4, cy + i * 12.0f, cs);
			}
		}
		else
		{
			// blinking continue marker
			PETextStyle more{}; more.layer = 185; more.color = PackRGBA(181, 127, 209);
			font.Draw(list, "v", x + bw - 12, y + kBoxH - 12, more);
		}
	}
}
