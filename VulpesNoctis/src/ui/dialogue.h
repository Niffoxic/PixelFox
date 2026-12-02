// vulpes noctis mit license
#pragma once

#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

#include "pixel_engine/gfx/draw_list.h"
#include "pixel_engine/gfx/font.h"

namespace vn
{
	class Assets;

	// branching dialogue runner
	class Dialogue final
	{
	public:
		using Condition = std::function<bool(const std::string&)>;
		using Action    = std::function<void(const std::string&)>;
		using Substitute = std::function<std::string(const std::string&)>;

		bool Load(const std::string& path, Assets& assets);
		void SetHooks(Condition cond, Action act, Substitute sub) { m_cond = std::move(cond); m_act = std::move(act); m_sub = std::move(sub); }

		// start speaker group
		bool Start(const std::string& entry);
		bool StartNode(const std::string& node);
		bool Active() const noexcept { return !m_current.empty(); }

		// per tick input
		void Update(float dt, bool confirm, bool up, bool down);
		void Draw(pixel_engine::PEDrawList& list, const pixel_engine::PEFont& font, int screenW, int screenH) const;

		size_t NodeCount() const noexcept { return m_nodes.size(); }
		// validate next links
		std::vector<std::string> BrokenLinks() const;

	private:
		struct Choice
		{
			std::string text, next, condition;
			std::vector<std::string> actions;
		};
		struct Node
		{
			std::string speaker, text, next;
			std::vector<std::string> actions;
			std::vector<Choice> choices;
		};
		struct Speaker
		{
			std::string name;
			const pixel_engine::PEImage* portrait{ nullptr };
			pixel_engine::PEPixel color{ 0xFFFFFFFFu };
		};
		struct Entry { std::string condition, node; };

		void Enter(const std::string& node);
		void Finish(const std::string& next);
		std::vector<const Choice*> VisibleChoices() const;
		bool Check(const std::string& condition) const;

	private:
		std::unordered_map<std::string, Node> m_nodes;
		std::unordered_map<std::string, Speaker> m_speakers;
		std::unordered_map<std::string, std::vector<Entry>> m_entries;
		Condition  m_cond;
		Action     m_act;
		Substitute m_sub;

		std::string m_current;
		std::string m_text; // substituted text
		float m_fReveal{ 0 }; // chars shown
		int   m_nChoice{ 0 };
	};
} // namespace vn
