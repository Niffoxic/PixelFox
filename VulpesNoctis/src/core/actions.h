// vulpes noctis mit license
#pragma once

#include "pixel_engine/platform/input.h"

namespace vn
{
	enum Action : uint32_t
	{
		Act_MoveUp, Act_MoveDown, Act_MoveLeft, Act_MoveRight,
		Act_Attack, Act_Dash, Act_Cast, Act_Interact, Act_Potion, Act_Skills,
		Act_Pause, Act_Confirm, Act_Back, Act_MenuUp, Act_MenuDown, Act_MenuLeft, Act_MenuRight,
		Act_Count
	};

	inline void BindDefaultActions(pixel_engine::PEInput& in)
	{
		using pixel_engine::PEBinding;
		using pixel_engine::PEMouseButton;
		using pixel_engine::PEPadButton;

		in.Bind(Act_MoveUp,    "move_up",    { PEBinding::Key('W'), PEBinding::Key(VK_UP),    PEBinding::Pad(PEPadButton::Up) });
		in.Bind(Act_MoveDown,  "move_down",  { PEBinding::Key('S'), PEBinding::Key(VK_DOWN),  PEBinding::Pad(PEPadButton::Down) });
		in.Bind(Act_MoveLeft,  "move_left",  { PEBinding::Key('A'), PEBinding::Key(VK_LEFT),  PEBinding::Pad(PEPadButton::Left) });
		in.Bind(Act_MoveRight, "move_right", { PEBinding::Key('D'), PEBinding::Key(VK_RIGHT), PEBinding::Pad(PEPadButton::Right) });
		in.Bind(Act_Attack,    "attack",     { PEBinding::Mouse(PEMouseButton::Left),  PEBinding::Key('J'), PEBinding::Pad(PEPadButton::X) });
		in.Bind(Act_Dash,      "dash",       { PEBinding::Key(VK_SPACE), PEBinding::Key(VK_SHIFT), PEBinding::Pad(PEPadButton::A) });
		in.Bind(Act_Cast,      "cast",       { PEBinding::Mouse(PEMouseButton::Right), PEBinding::Key('K'), PEBinding::Pad(PEPadButton::RT) });
		in.Bind(Act_Interact,  "interact",   { PEBinding::Key('E'), PEBinding::Pad(PEPadButton::Y) });
		in.Bind(Act_Potion,    "potion",     { PEBinding::Key('Q'), PEBinding::Pad(PEPadButton::LB) });
		in.Bind(Act_Skills,    "skills",     { PEBinding::Key(VK_TAB), PEBinding::Key('I'), PEBinding::Pad(PEPadButton::Back) });
		in.Bind(Act_Pause,     "pause",      { PEBinding::Key(VK_ESCAPE), PEBinding::Pad(PEPadButton::Start) });
		in.Bind(Act_Confirm,   "confirm",    { PEBinding::Key(VK_RETURN), PEBinding::Key(VK_SPACE), PEBinding::Key('E'), PEBinding::Pad(PEPadButton::A) });
		in.Bind(Act_Back,      "back",       { PEBinding::Key(VK_ESCAPE), PEBinding::Key(VK_BACK), PEBinding::Pad(PEPadButton::B) });
		in.Bind(Act_MenuUp,    "menu_up",    { PEBinding::Key('W'), PEBinding::Key(VK_UP),    PEBinding::Pad(PEPadButton::Up) });
		in.Bind(Act_MenuDown,  "menu_down",  { PEBinding::Key('S'), PEBinding::Key(VK_DOWN),  PEBinding::Pad(PEPadButton::Down) });
		in.Bind(Act_MenuLeft,  "menu_left",  { PEBinding::Key('A'), PEBinding::Key(VK_LEFT),  PEBinding::Pad(PEPadButton::Left) });
		in.Bind(Act_MenuRight, "menu_right", { PEBinding::Key('D'), PEBinding::Key(VK_RIGHT), PEBinding::Pad(PEPadButton::Right) });
	}
} // namespace vn
