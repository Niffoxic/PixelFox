// vulpes noctis mit license
#pragma once

#include <array>
#include <cstdint>

#include <flecs.h>

#include "core/assets.h"
#include "pixel_engine/gfx/draw_list.h"

// plain data only
namespace vn
{
	using pixel_engine::PEColor;

	struct Position     { float x{ 0 }, y{ 0 }; }; // feet in world pixels
	struct PrevPosition { float x{ 0 }, y{ 0 }; }; // last tick position
	struct Velocity     { float x{ 0 }, y{ 0 }; };
	struct Knockback    { float x{ 0 }, y{ 0 }; }; // decaying knockback

	// feet collision box
	struct Body
	{
		float halfW{ 5 }, halfH{ 3 };
		bool  pushable{ true }; // separated from bodies
		float mass{ 1.0f };
	};

	enum class Faction : uint8_t { Player, Enemy };

	// hittable body area
	struct Hurtbox
	{
		float halfW{ 6 }, halfH{ 8 }, offsetY{ -8 };
		Faction faction{ Faction::Enemy };
	};

	struct Health
	{
		float hp{ 10 }, max{ 10 };
		float invuln{ 0 }; // immunity seconds left
		float flash{ 0 }; // hit flash timer
		float lastHitX{ 0 }, lastHitY{ 0 };
		uint8_t lastSource{ 0 }; // last damage source
	};

	enum DamageSource : uint8_t { Source_None, Source_PlayerMelee, Source_PlayerSpell, Source_Enemy };

	// short lived damage area
	struct Hitbox
	{
		float halfW{ 8 }, halfH{ 8 };
		float damage{ 1 };
		float knockback{ 120 };
		Faction targets{ Faction::Enemy };
		float life{ 0.1f };
		flecs::entity_t owner{ 0 };
		std::array<flecs::entity_t, 16> alreadyHit{};
		uint8_t hitCount{ 0 };
		bool hitstop{ true };
		bool followOwner{ false }; // follows its owner
		float offsetX{ 0 }, offsetY{ 0 };
		uint8_t source{ Source_Enemy };
	};

	struct Projectile
	{
		float damage{ 2 };
		float knockback{ 80 };
		Faction targets{ Faction::Enemy };
		float life{ 2.0f };
		float radius{ 4 };
		bool  pierce{ false };
		PEColor trail{ 0.8f, 0.5f, 1.0f };
		uint8_t source{ Source_Enemy };
		std::array<flecs::entity_t, 8> alreadyHit{}; // targets already hit
		uint8_t hitCount{ 0 };
	};

	struct SpriteRender
	{
		const pixel_engine::PEImage* image{ nullptr };
		int16_t srcX{ 0 }, srcY{ 0 }, srcW{ 0 }, srcH{ 0 };
		float   pivotX{ 0 }, pivotY{ 0 }; // pivot from top left
		float   scale{ 1.0f };
		float   rotation{ 0.0f };
		uint16_t flags{ 0 };
		uint8_t layer{ 1 };
		pixel_engine::PEPixel tint{ 0xFFFFFFFFu };
		float   emissive{ 0.0f };
		float   z{ 0.0f }; // height above ground
		bool    shadow{ true }; // draw contact shadow
	};

	struct Animated
	{
		const AnimSet* set{ nullptr };
		AnimSet::ClipId clip{ AnimSet::Idle };
		Dir4  dir{ Dir4::Down };
		float time{ 0 };
		float speed{ 1.0f };
	};

	struct LightSource
	{
		PEColor color{ 1, 0.8f, 0.6f };
		float radius{ 80 };
		float intensity{ 1.0f };
		float height{ 20 };
		float flicker{ 0 };
		bool  shadows{ true };
		float offsetY{ -8 };
		float shadowStrength{ 1.0f };
	};

	struct Lifetime { float left{ 1.0f }; float fadeFrom{ 0.0f }; };

	// player components

	enum class PlayerState : uint8_t { Normal, Attacking, Dashing, Casting, Hurt, Dead };

	struct Player
	{
		PlayerState state{ PlayerState::Normal };
		float stateTime{ 0 };
		float facingX{ 0 }, facingY{ 1 };
		float aimX{ 1 }, aimY{ 0 };

		float stamina{ 100 }, maxStamina{ 100 };
		float mana{ 50 }, maxMana{ 50 };
		float staminaDelay{ 0 };

		int   combo{ 0 }; // combo step index
		float comboWindow{ 0 };
		bool  queuedAttack{ false };
		float dashCooldown{ 0 };
		float dashX{ 0 }, dashY{ 0 };
		float castCooldown{ 0 };
		float footstep{ 0 };

		float potionCooldown{ 0 };
		// progress lives in context
	};

	// enemy components

	enum class EnemyKind : uint8_t { Goblin, Skeleton, Mushroom, FireDog, Boss };
	enum class AIState : uint8_t { Idle, Wander, Chase, Windup, Attack, Recover, Flee, Dead };

	struct Enemy
	{
		EnemyKind kind{ EnemyKind::Goblin };
		AIState state{ AIState::Idle };
		float stateTime{ 0 };
		float speed{ 40 };
		float aggroRange{ 130 };
		float attackRange{ 18 };
		float windup{ 0.45f };
		float cooldown{ 0 };
		float damage{ 1 };
		float homeX{ 0 }, homeY{ 0 };
		float wanderX{ 0 }, wanderY{ 0 };
		float attackDirX{ 1 }, attackDirY{ 0 };
		bool  ranged{ false };
		int   xpReward{ 3 };
		int   phase{ 0 }; // boss phase
		int8_t elite{ -1 }; // guardian zone index
		const char* title{ nullptr };
		bool  dormant{ false }; // waits until woken
	};

	enum class NpcKind : uint8_t { Elder, Merchant };
	struct Npc { NpcKind kind{ NpcKind::Elder }; float bob{ 0 }; };

	struct MoonShard { int zone{ 0 }; float age{ 0 }; };

	// phantom dash afterimage
	struct Afterimage { float timer{ 0.35f }; };

	struct XPOrb   { int amount{ 1 }; float age{ 0 }; };
	struct Shrine  { bool activated{ false }; };
	struct Dead    {}; // dying tag
	struct CameraFocus {}; // camera follow tag
} // namespace vn
