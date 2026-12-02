// vulpes noctis mit license
#pragma once

#include <array>
#include <string>

#include <flecs.h>

#include "assets.h"
#include "progress.h"
#include "sound_bank.h"
#include "fx/fx.h"
#include "world/flow_field.h"
#include "world/tilemap.h"

namespace pixel_engine { class PEEngine; }

namespace vn
{
	// shared game context
	struct GameContext
	{
		pixel_engine::PEEngine* engine{ nullptr };
		Assets*  assets{ nullptr };
		TileMap* map{ nullptr };
		Fx*      fx{ nullptr };
		SoundBank* sound{ nullptr }; // null in headless tests
		FlowField flow; // paths toward player
		int       flowTick{ 0 };

		// animation sets
		AnimSet player, goblin, skeleton, mushroom, fireDog, boss;
		AnimSet elder, merchant, rotcapElite;

		// shared images
		const PEImage* tiles{ nullptr };
		const PEImage* pixel{ nullptr };
		const PEImage* slash{ nullptr };
		const PEImage* bolt{ nullptr };
		const PEImage* contactShadow{ nullptr };
		const PEImage* glow{ nullptr };
		const PEImage* torch{ nullptr };
		const PEImage* shrine{ nullptr };
		const PEImage* shardIcon{ nullptr };
		const PEImage* potionIcon{ nullptr };
		const PEImage* gateRune{ nullptr };
		std::array<const PEImage*, 3> trees{};
		std::array<const PEImage*, 3> rocks{};
		pixel_engine::PEPixel propTint{ 0xFFFFFFFFu };
		std::array<const PEImage*, Skill_Count> skillIcons{};

		// per tick values
		float camX{ 0 }, camY{ 0 }; // camera top left
		float aimWorldX{ 0 }, aimWorldY{ 0 };
		bool  aimFromMouse{ true };
		float time{ 0 };
		float dt{ 1.0f / 60.0f };

		flecs::entity playerEntity{};

		// saved progression
		Progress progress;

		// ui events
		bool  bossDefeated{ false };
		bool  playerDied{ false };
		bool  requestSave{ false };
		std::string banner; // big centred message
		std::string bannerSub;
		float bannerTime{ 0 };
		float interactHint{ 0 };
		std::string interactText;
		int   lastShardZone{ 0 };
	};

	inline void Banner(GameContext& ctx, std::string text, std::string sub = {}, float seconds = 2.5f)
	{
		ctx.banner = std::move(text); ctx.bannerSub = std::move(sub); ctx.bannerTime = seconds;
	}

	inline void PlaySfx(GameContext& ctx, Sfx sfx, float volume = 1.0f, float x = std::numeric_limits<float>::quiet_NaN())
	{
		if (ctx.sound) ctx.sound->Play(sfx, volume, x);
	}
} // namespace vn
