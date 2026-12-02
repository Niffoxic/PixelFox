// vulpes noctis mit license
#pragma once

// shared ui helpers

#include <cstdint>
#include <iterator>

#include "game.h"
#include "pixel_engine/gfx/image.h"

namespace vn::ui
{
	inline pixel_engine::PEPixel Col(uint32_t hex, uint32_t a = 255)
	{
		return pixel_engine::PackRGBA(((hex >> 16) & 0xFF) * a / 255, ((hex >> 8) & 0xFF) * a / 255, (hex & 0xFF) * a / 255, a);
	}

	struct Toggle { const char* label; bool Settings::* field; };
	inline constexpr Toggle kToggles[] =
	{
		{ "Fullscreen",    &Settings::fullscreen },
		{ "V-Sync",        &Settings::vsync },
		{ "CRT filter",    &Settings::crt },
		{ "Dithering",     &Settings::dither },
		{ "Shadows",       &Settings::shadows },
		{ "Screen shake",  &Settings::screenShake },
		{ "Profiler (F3)", &Settings::showFps },
	};
	inline constexpr int kToggleCount = static_cast<int>(std::size(kToggles));
	// volume sliders then back
	inline constexpr int kSettingsCount = kToggleCount + 3;

	enum class ShopItem : uint8_t { Potion, Satchel, Heartwood, Moonwater, Leave, Count };
	struct ShopDef { const char* name; const char* description; int price; };
	inline constexpr ShopDef kShop[] =
	{
		{ "Healing Potion",   "Restores half your health. [Q] / (LB) to drink.", 30 },
		{ "Potion Satchel",   "Carry one more potion (up to 6).",                120 },
		{ "Heartwood Charm",  "+2 maximum health (3 in stock).",                 100 },
		{ "Moonwater Vial",   "+10 maximum mana (3 in stock).",                  80 },
		{ "Leave",            "",                                                0 },
	};
}
