// vulpes noctis mit license
#pragma once

#include <flecs.h>

#include "components.h"
#include "core/context.h"
#include "pixel_engine/gfx/draw_list.h"

namespace vn
{
	// register gameplay systems
	void RegisterSystems(flecs::world& world, GameContext& ctx);

	// prefab spawners
	flecs::entity SpawnPlayer(flecs::world& world, GameContext& ctx, float x, float y);
	flecs::entity SpawnEnemy(flecs::world& world, GameContext& ctx, EnemyKind kind, float x, float y);
	flecs::entity SpawnElite(flecs::world& world, GameContext& ctx, Zone zone, float x, float y);
	flecs::entity SpawnShrine(flecs::world& world, GameContext& ctx, float x, float y);
	flecs::entity SpawnTorch(flecs::world& world, GameContext& ctx, float x, float y);

	// damage entry point
	void ApplyDamage(flecs::world& world, GameContext& ctx, flecs::entity target, float amount, float fromX, float fromY, float knockback, uint8_t source = Source_Enemy);
	flecs::entity SpawnNpc(flecs::world& world, GameContext& ctx, NpcKind kind, float x, float y);

	// build sprites and lights
	void ExtractRenderables(flecs::world& world, GameContext& ctx, pixel_engine::PEDrawList& list, float alpha);
} // namespace vn
