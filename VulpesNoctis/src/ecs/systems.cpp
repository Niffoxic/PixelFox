// vulpes noctis mit license
#include "systems.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <random>
#include <unordered_map>
#include <vector>

#include "core/actions.h"
#include "core/event_log.h"
#include "pixel_engine/app/engine.h"

using namespace pixel_engine;

namespace
{
	std::mt19937 g_rng{ 7u };

	float Rand(float a, float b) { return std::uniform_real_distribution<float>(a, b)(g_rng); }

	float Length(float x, float y) { return std::sqrt(x * x + y * y); }

	void Normalize(float& x, float& y)
	{
		const float l = Length(x, y);
		if (l > 1e-5f) { x /= l; y /= l; }
	}

	vn::Dir4 DirFrom(float x, float y, vn::Dir4 fallback)
	{
		if (std::fabs(x) < 0.01f && std::fabs(y) < 0.01f) return fallback;
		if (std::fabs(x) > std::fabs(y)) return x < 0 ? vn::Dir4::Left : vn::Dir4::Right;
		return y < 0 ? vn::Dir4::Up : vn::Dir4::Down;
	}

	// framerate independent approach
	float Approach(float cur, float target, float rate, float dt)
	{
		return target + (cur - target) * std::exp(-rate * dt);
	}

	struct PlayerTuning
	{
		static constexpr float kMoveSpeed     = 92.0f;
		static constexpr float kAccel         = 16.0f;
		static constexpr float kDashSpeed     = 290.0f;
		static constexpr float kDashTime      = 0.16f;
		static constexpr float kDashCost      = 25.0f;
		static constexpr float kDashCooldown  = 0.30f;
		static constexpr float kSwingTime     = 0.26f;
		static constexpr float kComboWindow   = 0.32f;
		static constexpr float kCastCost      = 12.0f;
		static constexpr float kCastCooldown  = 0.35f;
		static constexpr float kStaminaRegen  = 38.0f;
		static constexpr float kManaRegen     = 3.0f;
		static constexpr float kHurtTime      = 0.22f;
		static constexpr float kInvulnAfterHit = 0.8f;
	};

	PEPixel Col(uint32_t hex, uint32_t a = 255)
	{
		return PackRGBA(((hex >> 16) & 0xFF) * a / 255, ((hex >> 8) & 0xFF) * a / 255, (hex & 0xFF) * a / 255, a);
	}
}

// prefab spawning

flecs::entity vn::SpawnPlayer(flecs::world& world, GameContext& ctx, float x, float y)
{
	auto e = world.entity("Player")
		.set<Position>({ x, y })
		.set<PrevPosition>({ x, y })
		.set<Velocity>({})
		.set<Knockback>({})
		.set<Body>({ 4.0f, 2.5f, true, 1.0f })
		.set<Hurtbox>({ 5.0f, 7.0f, -7.0f, Faction::Player })
		.set<Health>({ 10.0f, 10.0f })
		.set<SpriteRender>({})
		.set<Animated>({ &ctx.player, AnimSet::Idle, Dir4::Down })
		.set<LightSource>({ { 1.0f, 0.86f, 0.7f }, 120.0f, 0.95f, 26.0f, 0.0f, true, -8.0f, 0.55f })
		.set<Player>({})
		.add<CameraFocus>();
	return e;
}

flecs::entity vn::SpawnEnemy(flecs::world& world, GameContext& ctx, EnemyKind kind, float x, float y)
{
	Enemy en{};
	en.kind = kind;
	en.homeX = en.wanderX = x;
	en.homeY = en.wanderY = y;
	Health hp{};
	Body body{ 5.0f, 3.0f, true, 1.0f };
	Hurtbox hurt{ 5.0f, 6.0f, -6.0f, Faction::Enemy };
	const AnimSet* set = &ctx.goblin;
	LightSource light{};
	bool hasLight = false;

	switch (kind)
	{
	case EnemyKind::Goblin:
		hp = { 8, 8 }; en.speed = 46; en.damage = 1; en.windup = 0.45f; en.xpReward = 4;
		break;
	case EnemyKind::Skeleton:
		set = &ctx.skeleton;
		hp = { 14, 14 }; en.speed = 34; en.damage = 2; en.windup = 0.6f; en.attackRange = 20; en.xpReward = 6;
		hurt = { 5.0f, 7.0f, -7.0f, Faction::Enemy };
		break;
	case EnemyKind::Mushroom:
		set = &ctx.mushroom;
		hp = { 6, 6 }; en.speed = 28; en.damage = 1; en.windup = 0.7f; en.ranged = true; en.attackRange = 100; en.xpReward = 5;
		light = { { 0.5f, 1.0f, 0.6f }, 36.0f, 0.6f, 10.0f, 0.2f, false, -6.0f }; hasLight = true;
		break;
	case EnemyKind::FireDog:
		set = &ctx.fireDog;
		hp = { 10, 10 }; en.speed = 72; en.damage = 1; en.windup = 0.3f; en.aggroRange = 160; en.xpReward = 5;
		light = { { 1.0f, 0.55f, 0.2f }, 50.0f, 0.9f, 12.0f, 0.35f, false, -6.0f }; hasLight = true;
		break;
	case EnemyKind::Boss:
		set = &ctx.boss;
		hp = { 140, 140 }; en.speed = 30; en.damage = 3; en.windup = 0.8f; en.attackRange = 34; en.aggroRange = 170; en.xpReward = 120;
		body = { 12.0f, 6.0f, false, 8.0f };
		en.dormant = true; en.title = "ASHBORN, THE DEMON LORD";
		hurt = { 16.0f, 18.0f, -20.0f, Faction::Enemy };
		light = { { 1.0f, 0.25f, 0.15f }, 110.0f, 1.0f, 30.0f, 0.25f, false, -30.0f }; hasLight = true;
		break;
	}

	SpriteRender look{};
	if (kind == EnemyKind::FireDog || kind == EnemyKind::Boss) look.emissive = 0.55f; // fire creatures glow
	auto e = world.entity()
		.set<Position>({ x, y })
		.set<PrevPosition>({ x, y })
		.set<Velocity>({})
		.set<Knockback>({})
		.set<Body>(body)
		.set<Hurtbox>(hurt)
		.set<Health>(hp)
		.set<SpriteRender>(look)
		.set<Animated>({ set, AnimSet::Idle, Dir4::Right, Rand(0, 1) })
		.set<Enemy>(en);
	if (hasLight) e.set<LightSource>(light);
	return e;
}

flecs::entity vn::SpawnElite(flecs::world& world, GameContext& ctx, Zone zone, float x, float y)
{
	const EnemyKind kind = zone == Zone::Ruins ? EnemyKind::Skeleton : zone == Zone::Grove ? EnemyKind::Mushroom : EnemyKind::FireDog;
	flecs::entity e = SpawnEnemy(world, ctx, kind, x, y);

	// guardian is stronger variant
	Enemy& en = e.get_mut<Enemy>();
	en.elite = static_cast<int8_t>(zone);
	en.damage += 1; en.aggroRange = 150; en.xpReward *= 6; en.windup *= 0.85f;
	en.title = zone == Zone::Ruins ? "THE BONE WARDEN" : zone == Zone::Grove ? "MOTHER ROT" : "THE CINDER SKULL";
	Health& hp = e.get_mut<Health>();
	hp.max *= 6.0f; hp.hp = hp.max;
	e.get_mut<SpriteRender>().scale = 2.0f;
	if (zone == Zone::Grove && ctx.rotcapElite.Get(AnimSet::Walk, Dir4::Down).Valid()) e.get_mut<Animated>().set = &ctx.rotcapElite;
	Body& b = e.get_mut<Body>(); b.halfW *= 1.5f; b.mass = 3.0f;
	Hurtbox& h = e.get_mut<Hurtbox>(); h.halfW *= 2.0f; h.halfH *= 2.0f; h.offsetY *= 2.0f;
	const PEColor glow = zone == Zone::Ruins ? PEColor{ 0.5f, 0.7f, 1.0f } : zone == Zone::Grove ? PEColor{ 0.4f, 1.0f, 0.6f } : PEColor{ 1.0f, 0.5f, 0.2f };
	e.set<LightSource>({ glow, 70.0f, 1.0f, 18.0f, 0.2f, false, -14.0f });
	return e;
}

flecs::entity vn::SpawnNpc(flecs::world& world, GameContext& ctx, NpcKind kind, float x, float y)
{
	auto e = world.entity()
		.set<Position>({ x, y }).set<PrevPosition>({ x, y })
		.set<SpriteRender>({})
		.set<Animated>({ kind == NpcKind::Elder ? &ctx.elder : &ctx.merchant, AnimSet::Idle, Dir4::Down })
		.set<Npc>({ kind, 0.0f });
	if (kind == NpcKind::Elder)
	{
		e.get_mut<SpriteRender>().emissive = 0.5f;
		e.set<LightSource>({ { 0.6f, 0.8f, 1.0f }, 70.0f, 0.8f, 20.0f, 0.15f, false, -10.0f });
	}
	else e.set<LightSource>({ { 1.0f, 0.75f, 0.4f }, 60.0f, 0.9f, 16.0f, 0.2f, true, -10.0f }); // his lantern
	return e;
}

flecs::entity vn::SpawnShrine(flecs::world& world, GameContext& ctx, float x, float y)
{
	SpriteRender s{};
	s.image = ctx.shrine; s.srcW = 24; s.srcH = 32; s.pivotX = 12; s.pivotY = 31;
	s.emissive = 0.0f;
	return world.entity()
		.set<Position>({ x, y })
		.set<PrevPosition>({ x, y })
		.set<SpriteRender>(s)
		.set<LightSource>({ { 0.45f, 0.8f, 1.0f }, 90.0f, 0.7f, 30.0f, 0.1f, true, -20.0f })
		.set<Shrine>({});
}

flecs::entity vn::SpawnTorch(flecs::world& world, GameContext& ctx, float x, float y)
{
	SpriteRender s{};
	s.image = ctx.torch; s.srcW = 8; s.srcH = 16; s.pivotX = 4; s.pivotY = 15;
	s.emissive = 0.6f; s.shadow = false;
	return world.entity()
		.set<Position>({ x, y })
		.set<PrevPosition>({ x, y })
		.set<SpriteRender>(s)
		.set<LightSource>({ { 1.0f, 0.62f, 0.28f }, 105.0f, 1.25f, 22.0f, 0.3f, true, -13.0f });
}

namespace
{
	void SpawnHitbox(flecs::world& world, flecs::entity owner, float x, float y, const vn::Hitbox& hb)
	{
		vn::Hitbox h = hb;
		h.owner = owner.id();
		world.entity().set<vn::Position>({ x, y }).set<vn::Hitbox>(h);
	}

	void SpawnSlashFx(flecs::world& world, vn::GameContext& ctx, float x, float y, float angle, bool big)
	{
		vn::SpriteRender s{};
		s.image = ctx.slash; s.srcW = 32; s.srcH = 32; s.pivotX = 16; s.pivotY = 16;
		s.rotation = angle; s.scale = big ? 1.35f : 1.0f;
		s.flags = SpriteFlag_Additive | SpriteFlag_Unlit; s.emissive = 1.0f; s.layer = 2; s.shadow = false;
		world.entity()
			.set<vn::Position>({ x, y }).set<vn::PrevPosition>({ x, y })
			.set<vn::SpriteRender>(s)
			.set<vn::Lifetime>({ 0.12f, 0.12f })
			.set<vn::LightSource>({ { 0.9f, 0.85f, 1.0f }, 40.0f, 0.8f, 12.0f, 0.0f, false, 0.0f });
	}

	void SpawnProjectile(flecs::world& world, vn::GameContext& ctx, float x, float y, float dx, float dy, float speed,
		const vn::Projectile& p, vn::PEColor lightColor, bool enemyShot)
	{
		vn::SpriteRender s{};
		s.image = ctx.bolt; s.srcW = 8; s.srcH = 8; s.pivotX = 4; s.pivotY = 4;
		s.flags = SpriteFlag_Unlit; s.emissive = 1.0f; s.layer = 2; s.z = 8.0f;
		if (enemyShot) s.tint = Col(0x9cff9c);
		world.entity()
			.set<vn::Position>({ x, y }).set<vn::PrevPosition>({ x, y })
			.set<vn::Velocity>({ dx * speed, dy * speed })
			.set<vn::SpriteRender>(s)
			.set<vn::Projectile>(p)
			.set<vn::LightSource>({ lightColor, 56.0f, 1.0f, 10.0f, 0.1f, false, -8.0f });
	}

	void DropXP(flecs::world& world, vn::GameContext& ctx, float x, float y, int total)
	{
		const int orbs = std::clamp(total / 2, 1, 12);
		for (int i = 0; i < orbs; ++i)
		{
			vn::SpriteRender s{};
			s.image = ctx.glow; s.srcW = 6; s.srcH = 6; s.pivotX = 3; s.pivotY = 3;
			s.flags = SpriteFlag_Unlit | SpriteFlag_Additive; s.emissive = 1.0f; s.layer = 2;
			s.tint = Col(0x7dd3fc); s.z = 4.0f; s.shadow = false;
			const float a = Rand(0, 6.283f), sp = Rand(30, 80);
			world.entity()
				.set<vn::Position>({ x, y }).set<vn::PrevPosition>({ x, y })
				.set<vn::Velocity>({ std::cos(a) * sp, std::sin(a) * sp })
				.set<vn::SpriteRender>(s)
				.set<vn::XPOrb>({ total / orbs + (i < total % orbs ? 1 : 0), 0.0f });
		}
	}
}

// damage handling

void vn::ApplyDamage(flecs::world& world, GameContext& ctx, flecs::entity target, float amount, float fromX, float fromY, float knockback, uint8_t source)
{
	if (!target.is_alive() || target.has<Dead>()) return;
	Health* hp = target.try_get_mut<Health>();
	const Position* pos = target.try_get<Position>();
	if (!hp || !pos || hp->invuln > 0.0f) return;

	hp->hp -= amount;
	hp->flash = 0.12f;
	hp->lastSource = source;
	EventLog("damage {} -> {} (hp {:.1f}/{:.1f}) from ({:.0f},{:.0f}) kb {:.0f}",
		amount, target.has<Player>() ? std::string("player") : std::to_string(static_cast<int>(target.has<Enemy>() ? target.get<Enemy>().kind : EnemyKind::Goblin)),
		hp->hp, hp->max, fromX, fromY, knockback);
	hp->lastHitX = fromX; hp->lastHitY = fromY;

	float kx = pos->x - fromX, ky = pos->y - fromY;
	Normalize(kx, ky);
	if (Knockback* kb = target.try_get_mut<Knockback>())
	{
		const Body* body = target.try_get<Body>();
		const float mass = body ? body->mass : 1.0f;
		kb->x += kx * knockback / mass;
		kb->y += ky * knockback / mass;
	}

	const bool isPlayer = target.has<Player>();
	const Hurtbox* hb = target.try_get<Hurtbox>();
	const float cy = pos->y + (hb ? hb->offsetY : -8.0f);

	BurstDesc blood{};
	blood.count = isPlayer ? 10 : 8;
	blood.color = isPlayer ? Col(0xff4d6d) : Col(0xe8e0c8);
	blood.colorB = isPlayer ? Col(0xa0182c) : Col(0x9b8f7a);
	blood.dirX = kx; blood.dirY = ky; blood.spread = 0.9f;
	blood.speedMin = 40; blood.speedMax = 120;
	ctx.fx->Burst(pos->x, cy, blood);
	ctx.fx->Number(pos->x, cy - 10, std::format("{}", static_cast<int>(std::round(amount))),
		isPlayer ? Col(0xff6b6b) : (amount >= 4 ? Col(0xffd166) : Col(0xffffff)));

	PlaySfx(ctx, isPlayer ? Sfx::Hurt : Sfx::Hit, isPlayer ? 0.9f : 0.7f, pos->x);
	if (isPlayer)
	{
		hp->invuln = PlayerTuning::kInvulnAfterHit;
		Player& pl = target.get_mut<Player>();
		if (pl.state != PlayerState::Dead) { pl.state = PlayerState::Hurt; pl.stateTime = 0; }
		ctx.fx->Shake(4.0f);
		ctx.fx->Hitstop(0.07f);
		ctx.engine->Input().SetRumble(0.6f, 0.8f, 0.18f);
	}
	else
	{
		ctx.fx->Shake(amount >= 4 ? 2.5f : 1.2f);
		if (Enemy* en = target.try_get_mut<Enemy>())
		{
			// interrupt non boss windup
			if (en->kind != EnemyKind::Boss && (en->state == AIState::Windup || en->state == AIState::Idle || en->state == AIState::Wander))
			{
				en->state = AIState::Recover; en->stateTime = 0;
			}
		}
	}
	(void)world;
}

// gameplay systems

void vn::RegisterSystems(flecs::world& world, GameContext& ctx)
{
	GameContext* g = &ctx;
	auto hurtQuery = world.query_builder<const Position, const Hurtbox>().without<Dead>().cached().build();

	// previous position
	world.system<const Position, PrevPosition>("StorePrevious")
		.each([](const Position& p, PrevPosition& prev) { prev.x = p.x; prev.y = p.y; });

	// player system
	world.system<Position, Velocity, Player, Health, Animated>("PlayerControl")
		.each([g, &world](flecs::entity e, Position& pos, Velocity& vel, Player& pl, Health& hp, Animated& anim)
		{
			const float dt = g->dt;
			const Progress& prog = g->progress;
			PEInput& in = g->engine->Input();
			pl.stateTime += dt;
			pl.dashCooldown   = std::max(0.0f, pl.dashCooldown - dt);
			pl.castCooldown   = std::max(0.0f, pl.castCooldown - dt);
			pl.comboWindow    = std::max(0.0f, pl.comboWindow - dt);
			pl.staminaDelay   = std::max(0.0f, pl.staminaDelay - dt);
			pl.potionCooldown = std::max(0.0f, pl.potionCooldown - dt);
			pl.maxMana = prog.maxMana;
			hp.max = prog.maxHp;
			if (pl.staminaDelay <= 0.0f) pl.stamina = std::min(pl.maxStamina, pl.stamina + PlayerTuning::kStaminaRegen * dt);
			const float manaRegen = PlayerTuning::kManaRegen * (prog.Has(Skill_Wellspring) ? 2.0f : 1.0f);
			pl.mana = std::min(pl.maxMana, pl.mana + manaRegen * dt);

			if (pl.state == PlayerState::Dead)
			{
				vel = {};
				anim.clip = AnimSet::Death;
				if (pl.stateTime > 1.6f) g->playerDied = true;
				return;
			}
			if (hp.hp <= 0.0f)
			{
				pl.state = PlayerState::Dead; pl.stateTime = 0; anim.time = 0;
				g->fx->Shake(6.0f);
				return;
			}

			// movement intent
			float mx = 0, my = 0;
			if (in.ActionDown(Act_MoveLeft))  mx -= 1;
			if (in.ActionDown(Act_MoveRight)) mx += 1;
			if (in.ActionDown(Act_MoveUp))    my -= 1;
			if (in.ActionDown(Act_MoveDown))  my += 1;
			mx += in.LeftStickX(); my += in.LeftStickY();
			const float mlen = Length(mx, my);
			if (mlen > 1.0f) { mx /= mlen; my /= mlen; }

			// aim direction
			float ax = pl.aimX, ay = pl.aimY;
			if (in.UsingGamepad())
			{
				if (Length(in.RightStickX(), in.RightStickY()) > 0.3f) { ax = in.RightStickX(); ay = in.RightStickY(); }
				else if (mlen > 0.2f) { ax = mx; ay = my; }
			}
			else
			{
				ax = g->aimWorldX - pos.x; ay = g->aimWorldY - (pos.y - 8.0f);
			}
			Normalize(ax, ay);
			if (Length(ax, ay) > 0.5f) { pl.aimX = ax; pl.aimY = ay; }
			if (mlen > 0.1f) { pl.facingX = mx; pl.facingY = my; }

			// drink potion
			if (in.ActionPressed(Act_Potion) && pl.potionCooldown <= 0.0f && g->progress.potions > 0 && hp.hp < hp.max)
			{
				--g->progress.potions;
				pl.potionCooldown = 1.0f;
				hp.hp = std::min(hp.max, hp.hp + hp.max * 0.5f);
				PlaySfx(*g, Sfx::Pickup, 0.8f);
				BurstDesc b{}; b.count = 24; b.color = Col(0xff6b6b); b.colorB = Col(0xffd166); b.additive = true; b.emissive = 1;
				b.speedMin = 10; b.speedMax = 40; b.upward = 50; b.gravity = -10; b.lifeMax = 0.8f;
				g->fx->Burst(pos.x, pos.y - 12, b);
			}

			const float dashCost = PlayerTuning::kDashCost * (prog.Has(Skill_SecondWind) ? 0.6f : 1.0f);
			const float dashTime = PlayerTuning::kDashTime * (prog.Has(Skill_Shadowstep) ? 1.35f : 1.0f);
			const float comboWindow = PlayerTuning::kComboWindow * (prog.Has(Skill_Momentum) ? 1.5f : 1.0f);

			auto startAttack = [&]()
			{
				pl.state = PlayerState::Attacking; pl.stateTime = 0;
				pl.combo = (pl.comboWindow > 0.0f) ? (pl.combo + 1) % 3 : 0;
				pl.queuedAttack = false;
				anim.time = 0;
				pl.facingX = pl.aimX; pl.facingY = pl.aimY;
			};

			auto startDash = [&]()
			{
				pl.state = PlayerState::Dashing; pl.stateTime = 0;
				pl.stamina -= dashCost; pl.staminaDelay = 0.5f;
				pl.dashX = mlen > 0.1f ? mx : pl.facingX; pl.dashY = mlen > 0.1f ? my : pl.facingY;
				Normalize(pl.dashX, pl.dashY);
				PlaySfx(*g, Sfx::Dash, 0.6f);
				hp.invuln = std::max(hp.invuln, dashTime + (prog.Has(Skill_Shadowstep) ? 0.16f : 0.06f));
				anim.time = 0;
				if (prog.Has(Skill_TwinFang))
				{
					// blade travels with dash
					Hitbox hb{}; hb.halfW = 10; hb.halfH = 10; hb.damage = 2; hb.knockback = 90; hb.targets = Faction::Enemy;
					hb.life = dashTime; hb.followOwner = true; hb.offsetY = -7; hb.source = Source_PlayerMelee; hb.hitstop = false;
					SpawnHitbox(world, e, pos.x, pos.y - 7, hb);
				}
				if (prog.Has(Skill_Phantom))
				{
					SpriteRender ghost = e.get<SpriteRender>();
					ghost.tint = PackRGBA(120, 90, 200, 150); ghost.flags |= SpriteFlag_Unlit; ghost.emissive = 0.6f; ghost.shadow = false;
					world.entity().set<Position>(pos).set<PrevPosition>({ pos.x, pos.y }).set<SpriteRender>(ghost).set<Afterimage>({ 0.35f });
				}
			};

			auto castBolt = [&](float dx, float dy)
			{
				Projectile p{}; p.damage = prog.Has(Skill_Focus) ? 5.0f : 3.0f; p.knockback = 90; p.targets = Faction::Enemy;
				p.life = 1.6f; p.radius = 4; p.pierce = prog.Has(Skill_Splinter); p.source = Source_PlayerSpell;
				SpawnProjectile(world, *g, pos.x + dx * 10, pos.y - 8 + dy * 10, dx, dy, 230.0f, p, { 0.75f, 0.45f, 1.0f }, false);
			};

			switch (pl.state)
			{
			case PlayerState::Normal:
			{
				const float speed = PlayerTuning::kMoveSpeed * (prog.Has(Skill_Fleet) ? 1.12f : 1.0f);
				vel.x = Approach(vel.x, mx * speed, PlayerTuning::kAccel, dt);
				vel.y = Approach(vel.y, my * speed, PlayerTuning::kAccel, dt);
				anim.clip = mlen > 0.1f ? AnimSet::Walk : AnimSet::Idle;
				anim.dir  = DirFrom(in.UsingGamepad() ? pl.facingX : pl.aimX, in.UsingGamepad() ? pl.facingY : pl.aimY, anim.dir);

				if (mlen > 0.1f)
				{
					pl.footstep -= dt;
					if (pl.footstep <= 0.0f)
					{
						pl.footstep = 0.28f;
						PlaySfx(*g, Sfx::Step, 0.25f);
						BurstDesc dust{}; dust.count = 2; dust.color = Col(0x6b5a48, 200); dust.speedMin = 5; dust.speedMax = 15;
						dust.upward = 8; dust.lifeMin = 0.2f; dust.lifeMax = 0.35f;
						g->fx->Burst(pos.x, pos.y, dust);
					}
				}

				if (in.ActionPressed(Act_Attack)) startAttack();
				else if (in.ActionPressed(Act_Dash) && pl.dashCooldown <= 0.0f && pl.stamina >= dashCost) startDash();
				else if (in.ActionPressed(Act_Cast) && pl.castCooldown <= 0.0f && pl.mana >= PlayerTuning::kCastCost)
				{
					pl.state = PlayerState::Casting; pl.stateTime = 0;
					pl.castCooldown = PlayerTuning::kCastCooldown;
					PlaySfx(*g, Sfx::Spell, 0.7f);
					if (prog.Has(Skill_Starfall) && pl.mana >= pl.maxMana - 0.5f)
					{
						// full mana bolt ring
						for (int i = 0; i < 12; ++i) castBolt(std::cos(i * 0.5236f), std::sin(i * 0.5236f));
						pl.mana = 0.0f;
						g->fx->Shake(3.0f);
					}
					else
					{
						pl.mana -= PlayerTuning::kCastCost;
						castBolt(pl.aimX, pl.aimY);
						if (prog.Has(Skill_Triad))
						{
							const float a = std::atan2(pl.aimY, pl.aimX);
							castBolt(std::cos(a - 0.26f), std::sin(a - 0.26f));
							castBolt(std::cos(a + 0.26f), std::sin(a + 0.26f));
						}
					}
					BurstDesc spark{}; spark.count = 10; spark.color = Col(0xc58cff); spark.colorB = Col(0xffffff);
					spark.additive = true; spark.emissive = 1; spark.dirX = pl.aimX; spark.dirY = pl.aimY; spark.spread = 0.6f;
					spark.speedMin = 40; spark.speedMax = 110; spark.gravity = 0; spark.upward = 0;
					g->fx->Burst(pos.x + pl.aimX * 10, pos.y - 6 + pl.aimY * 10, spark);
					anim.time = 0;
				}
				break;
			}

			case PlayerState::Attacking:
			{
				// small swing lunge
				const float lunge = pl.stateTime < 0.08f ? (prog.Has(Skill_Momentum) ? 105.0f : 70.0f) : 0.0f;
				vel.x = Approach(vel.x, pl.aimX * lunge, 20.0f, dt);
				vel.y = Approach(vel.y, pl.aimY * lunge, 20.0f, dt);
				anim.clip = AnimSet::Attack;
				anim.dir = DirFrom(pl.aimX, pl.aimY, anim.dir);

				const float prev = pl.stateTime - dt;
				if (prev < 0.06f && pl.stateTime >= 0.06f)
				{
					const bool finisher = pl.combo == 2;
					const float bonus = prog.Has(Skill_KeenEdge) ? 1.0f : 0.0f;
					Hitbox hb{};
					hb.halfW = finisher ? 15.0f : 12.0f; hb.halfH = finisher ? 13.0f : 10.0f;
					hb.damage = (finisher ? 4.0f : 2.0f) + bonus;
					hb.knockback = finisher ? 240.0f : 120.0f;
					hb.targets = Faction::Enemy; hb.life = 0.08f; hb.source = Source_PlayerMelee;
					const float reach = finisher ? 17.0f : 14.0f;
					float hx = pos.x + pl.aimX * reach, hy = pos.y - 7.0f + pl.aimY * reach;
					if (finisher && prog.Has(Skill_Whirlwind))
					{
						// finisher hits all around
						hb.halfW = 26.0f; hb.halfH = 20.0f; hx = pos.x; hy = pos.y - 7.0f;
						for (int k = 0; k < 4; ++k) SpawnSlashFx(world, *g, pos.x + std::cos(k * 1.5708f) * 14, pos.y - 10 + std::sin(k * 1.5708f) * 10, k * 1.5708f, true);
					}
					SpawnHitbox(world, e, hx, hy, hb);
					SpawnSlashFx(world, *g, hx, hy, std::atan2(pl.aimY, pl.aimX), finisher);
					if (finisher && prog.Has(Skill_Moonblade))
					{
						Projectile wave{}; wave.damage = 3 + bonus; wave.knockback = 140; wave.targets = Faction::Enemy;
						wave.life = 0.6f; wave.radius = 8; wave.pierce = true; wave.source = Source_PlayerMelee; wave.trail = { 0.85f, 0.85f, 1.0f };
						SpawnProjectile(world, *g, hx, hy, pl.aimX, pl.aimY, 260.0f, wave, { 0.8f, 0.8f, 1.0f }, false);
					}
					if (pl.combo == 1)
					{
						BurstDesc sp{}; sp.count = 4; sp.color = Col(0xfff4d6); sp.additive = true; sp.emissive = 1;
						sp.dirX = pl.aimX; sp.dirY = pl.aimY; sp.spread = 0.8f; sp.gravity = 0; sp.upward = 0; sp.lifeMax = 0.2f;
						g->fx->Burst(hx, hy, sp);
					}
				}

				// buffer next press
				if (in.ActionPressed(Act_Attack) && pl.stateTime > PlayerTuning::kSwingTime * 0.4f) pl.queuedAttack = true;
				if (in.ActionPressed(Act_Dash) && pl.stateTime > 0.1f && pl.stamina >= dashCost)
				{
					startDash(); // dash cancel
					break;
				}
				if (pl.stateTime >= PlayerTuning::kSwingTime)
				{
					pl.comboWindow = comboWindow;
					if (pl.queuedAttack && pl.combo < 2) startAttack();
					else { pl.state = PlayerState::Normal; pl.stateTime = 0; if (pl.combo == 2) pl.comboWindow = 0; }
				}
				break;
			}

			case PlayerState::Dashing:
			{
				const float dashSpeed = PlayerTuning::kDashSpeed * (prog.Has(Skill_Shadowstep) ? 1.1f : 1.0f);
				vel.x = pl.dashX * dashSpeed;
				vel.y = pl.dashY * dashSpeed;
				anim.clip = AnimSet::Dash;
				anim.dir = DirFrom(pl.dashX, pl.dashY, anim.dir);
				BurstDesc trail{}; trail.count = 2; trail.color = Col(0xb8a9ff); trail.additive = true; trail.emissive = 0.6f;
				trail.speedMin = 0; trail.speedMax = 10; trail.gravity = 0; trail.upward = 4; trail.lifeMin = 0.15f; trail.lifeMax = 0.3f; trail.size = 2;
				g->fx->Burst(pos.x, pos.y - 12, trail);
				if (pl.stateTime >= dashTime)
				{
					pl.state = PlayerState::Normal; pl.stateTime = 0;
					pl.dashCooldown = PlayerTuning::kDashCooldown;
					vel.x *= 0.35f; vel.y *= 0.35f;
				}
				break;
			}

			case PlayerState::Casting:
				vel.x = Approach(vel.x, 0, 12.0f, dt);
				vel.y = Approach(vel.y, 0, 12.0f, dt);
				anim.clip = AnimSet::Cast;
				anim.dir = DirFrom(pl.aimX, pl.aimY, anim.dir);
				if (pl.stateTime > 0.18f) { pl.state = PlayerState::Normal; pl.stateTime = 0; }
				break;

			case PlayerState::Hurt:
				vel.x = Approach(vel.x, 0, 10.0f, dt);
				vel.y = Approach(vel.y, 0, 10.0f, dt);
				anim.clip = AnimSet::Hurt;
				if (pl.stateTime > PlayerTuning::kHurtTime) { pl.state = PlayerState::Normal; pl.stateTime = 0; }
				break;

			case PlayerState::Dead:
				break;
			}
		});

	// pathing system
	world.system("BuildFlowField")
		.run([g](flecs::iter& it)
		{
			while (it.next()) {}
			if (g->flowTick++ % 12 != 0) return;
			const flecs::entity p = g->playerEntity;
			if (!p.is_alive()) return;
			const Position& pos = p.get<Position>();
			g->flow.Build(*g->map, pos.x, pos.y - 2.0f);
		});

	// enemy ai
	world.system<Position, Velocity, Enemy, Health, Animated>("EnemyAI")
		.without<Dead>()
		.each([g, &world](flecs::entity e, Position& pos, Velocity& vel, Enemy& en, Health& hp, Animated& anim)
		{
			const float dt = g->dt;
			en.stateTime += dt;
			en.cooldown = std::max(0.0f, en.cooldown - dt);

			const flecs::entity player = g->playerEntity;
			const Position* pp = player.is_alive() ? player.try_get<Position>() : nullptr;
			const Player* pl = player.is_alive() ? player.try_get<Player>() : nullptr;
			const bool playerAlive = pp && pl && pl->state != PlayerState::Dead;
			float tx = pp ? pp->x - pos.x : 0.0f, ty = pp ? pp->y - pos.y : 0.0f;
			const float dist = Length(tx, ty);
			float nx = tx, ny = ty; Normalize(nx, ny);

			auto canSee = [&]() { return playerAlive && dist < en.aggroRange && g->map->LineOfSight(pos.x, pos.y - 6, pp->x, pp->y - 6); };
			auto go = [&](AIState s) { en.state = s; en.stateTime = 0; };
			const bool boss = en.kind == EnemyKind::Boss;
			if (en.dormant) { vel = {}; anim.clip = AnimSet::Idle; return; }

			if (boss && en.phase == 0 && hp.hp < hp.max * 0.5f)
			{
				en.phase = 1; en.speed *= 1.35f; en.windup *= 0.75f;
				g->fx->Shake(8.0f);
				BurstDesc b{}; b.count = 60; b.color = Col(0xff5a36); b.colorB = Col(0xffd166); b.additive = true; b.emissive = 1;
				b.speedMin = 60; b.speedMax = 180; b.lifeMax = 0.9f;
				g->fx->Burst(pos.x, pos.y - 20, b);
			}

			switch (en.state)
			{
			case AIState::Idle:
			case AIState::Wander:
			{
				if (canSee()) { go(AIState::Chase); break; }
				float wx = en.wanderX - pos.x, wy = en.wanderY - pos.y;
				if (Length(wx, wy) < 4.0f || en.stateTime > 4.0f)
				{
					en.wanderX = en.homeX + Rand(-48, 48); en.wanderY = en.homeY + Rand(-48, 48);
					go(Rand(0, 1) < 0.5f ? AIState::Idle : AIState::Wander);
				}
				if (en.state == AIState::Wander)
				{
					Normalize(wx, wy);
					vel.x = Approach(vel.x, wx * en.speed * 0.4f, 6.0f, dt);
					vel.y = Approach(vel.y, wy * en.speed * 0.4f, 6.0f, dt);
				}
				else { vel.x = Approach(vel.x, 0, 8.0f, dt); vel.y = Approach(vel.y, 0, 8.0f, dt); }
				break;
			}

			case AIState::Chase:
			{
				if (!playerAlive || dist > en.aggroRange * 1.6f) { go(AIState::Wander); break; }
				float want = en.speed;
				if (en.ranged)
				{
					// keep distance and shoot
					if (dist < 60.0f) want = -en.speed;
					else if (dist < en.attackRange) want = 0.0f;
				}
				// chase or follow flow
				float mx = nx, my = ny;
				if (want > 0.0f && !canSee())
				{
					float fx = 0, fy = 0;
					if (g->flow.Direction(pos.x, pos.y - 2.0f, fx, fy)) { mx = fx; my = fy; }
				}
				vel.x = Approach(vel.x, mx * want, 7.0f, dt);
				vel.y = Approach(vel.y, my * want, 7.0f, dt);
				if (dist < en.attackRange && en.cooldown <= 0.0f && canSee())
				{
					en.attackDirX = nx; en.attackDirY = ny;
					go(AIState::Windup);
				}
				break;
			}

			case AIState::Windup:
			{
				vel.x = Approach(vel.x, 0, 14.0f, dt);
				vel.y = Approach(vel.y, 0, 14.0f, dt);
				if (!en.ranged && playerAlive) { en.attackDirX = nx; en.attackDirY = ny; }
				if (en.stateTime >= en.windup)
				{
					if (en.ranged)
					{
						Projectile p{}; p.damage = en.damage; p.knockback = 60; p.targets = Faction::Player; p.life = 2.5f; p.radius = 3;
						SpawnProjectile(world, *g, pos.x, pos.y - 8, en.attackDirX, en.attackDirY, 95.0f, p, { 0.4f, 1.0f, 0.5f }, true);
					}
					else if (boss)
					{
						// boss ground slam
						Hitbox hb{}; hb.halfW = 30; hb.halfH = 22; hb.damage = en.damage; hb.knockback = 260;
						hb.targets = Faction::Player; hb.life = 0.12f;
						SpawnHitbox(world, e, pos.x + en.attackDirX * 16, pos.y - 6 + en.attackDirY * 12, hb);
						g->fx->Shake(5.0f);
						PlaySfx(*g, Sfx::Slam, 0.9f, pos.x);
						BurstDesc d{}; d.count = 30; d.color = Col(0x6b5a48); d.colorB = Col(0xff7b3a); d.speedMin = 60; d.speedMax = 150;
						g->fx->Burst(pos.x + en.attackDirX * 16, pos.y, d);
						if (en.phase == 1)
						{
							for (int i = 0; i < 10; ++i)
							{
								const float a = i * 0.6283f + g->time;
								Projectile p{}; p.damage = 2; p.knockback = 90; p.targets = Faction::Player; p.life = 2.0f; p.radius = 4;
								SpawnProjectile(world, *g, pos.x, pos.y - 16, std::cos(a), std::sin(a), 85.0f, p, { 1.0f, 0.4f, 0.2f }, true);
							}
						}
					}
					else
					{
						Hitbox hb{}; hb.halfW = 9; hb.halfH = 8; hb.damage = en.damage; hb.knockback = 160;
						hb.targets = Faction::Player; hb.life = 0.1f;
						SpawnHitbox(world, e, pos.x + en.attackDirX * 12, pos.y - 7 + en.attackDirY * 10, hb);
						vel.x = en.attackDirX * en.speed * 2.2f; // enemy lunge
						vel.y = en.attackDirY * en.speed * 2.2f;
					}
					go(AIState::Recover);
					en.cooldown = boss ? 1.1f : (en.ranged ? 1.6f : 0.9f);
				}
				break;
			}

			case AIState::Recover:
				vel.x = Approach(vel.x, 0, 6.0f, dt);
				vel.y = Approach(vel.y, 0, 6.0f, dt);
				if (en.stateTime > (boss ? 0.6f : 0.45f)) go(playerAlive ? AIState::Chase : AIState::Wander);
				break;

			default:
				break;
			}

			// enemy animation
			const float speed = Length(vel.x, vel.y);
			if (en.state == AIState::Windup) anim.clip = AnimSet::Attack;
			else if (hp.flash > 0.0f)        anim.clip = AnimSet::Hurt;
			else                             anim.clip = speed > 6.0f ? AnimSet::Walk : AnimSet::Idle;
			const float fx = en.state == AIState::Windup ? en.attackDirX : vel.x;
			if (std::fabs(fx) > 1.0f) anim.dir = fx < 0 ? Dir4::Left : Dir4::Right;
		});

	// movement system
	world.system<Position, Velocity, Knockback, const Body>("MoveBodies")
		.each([g](Position& pos, Velocity& vel, Knockback& kb, const Body& body)
		{
			const float dt = g->dt;
			const float dx = (vel.x + kb.x) * dt, dy = (vel.y + kb.y) * dt;
			float cx = pos.x, cy = pos.y - body.halfH;
			if (g->map->MoveBox(cx, cy, body.halfW, body.halfH, dx, dy))
			{
				// bounce knockback off walls
				kb.x *= -0.3f; kb.y *= -0.3f;
			}
			pos.x = cx; pos.y = cy + body.halfH;
			const float decay = std::exp(-12.0f * dt);
			kb.x *= decay; kb.y *= decay;
		});

	// soft crowd separation
	world.system<const Position, const Body>("SeparateBodies")
		.without<Dead>()
		.run([g](flecs::iter& it)
		{
			struct Item { flecs::entity e; float x, y, r, mass; bool pushable; };
			static std::vector<Item> items;
			items.clear();
			while (it.next())
			{
				auto p = it.field<const Position>(0);
				auto b = it.field<const Body>(1);
				for (auto i : it) items.push_back({ it.entity(i), p[i].x, p[i].y, b[i].halfW + 1.0f, b[i].mass, b[i].pushable });
			}

			constexpr float kCell = 24.0f;
			std::unordered_map<int64_t, std::vector<uint32_t>> grid;
			auto key = [](int cx, int cy) { return (static_cast<int64_t>(cx) << 32) ^ static_cast<uint32_t>(cy); };
			for (uint32_t i = 0; i < items.size(); ++i)
				grid[key(static_cast<int>(items[i].x / kCell), static_cast<int>(items[i].y / kCell))].push_back(i);

			for (uint32_t i = 0; i < items.size(); ++i)
			{
				Item& a = items[i];
				const int cx = static_cast<int>(a.x / kCell), cy = static_cast<int>(a.y / kCell);
				for (int oy = -1; oy <= 1; ++oy)
					for (int ox = -1; ox <= 1; ++ox)
					{
						const auto found = grid.find(key(cx + ox, cy + oy));
						if (found == grid.end()) continue;
						for (uint32_t j : found->second)
						{
							if (j <= i) continue;
							Item& b = items[j];
							float dx = b.x - a.x, dy = b.y - a.y;
							const float d = Length(dx, dy), minD = a.r + b.r;
							if (d >= minD || d < 1e-4f) continue;
							dx /= d; dy /= d;
							const float push = (minD - d) * 0.5f;
							const float wa = a.pushable ? b.mass / (a.mass + b.mass) : 0.0f;
							const float wb = b.pushable ? a.mass / (a.mass + b.mass) : 0.0f;
							Position& pa = a.e.get_mut<Position>();
							Position& pb = b.e.get_mut<Position>();
							const Body& ba = a.e.get<Body>();
							const Body& bb = b.e.get<Body>();
							float ax = pa.x, ay = pa.y - ba.halfH, bx = pb.x, by = pb.y - bb.halfH;
							g->map->MoveBox(ax, ay, ba.halfW, ba.halfH, -dx * push * wa * 2, -dy * push * wa * 2);
							g->map->MoveBox(bx, by, bb.halfW, bb.halfH, dx * push * wb * 2, dy * push * wb * 2);
							pa.x = ax; pa.y = ay + ba.halfH; pb.x = bx; pb.y = by + bb.halfH;
							a.x = pa.x; a.y = pa.y; b.x = pb.x; b.y = pb.y;
						}
					}
			}
		});

	// projectile system
	world.system<Position, const Velocity, Projectile, const SpriteRender>("Projectiles")
		.each([g, &world, hurtQuery](flecs::entity e, Position& pos, const Velocity& vel, Projectile& p, const SpriteRender& s)
		{
			const float dt = g->dt;
			pos.x += vel.x * dt; pos.y += vel.y * dt;
			p.life -= dt;

			BurstDesc trail{}; trail.count = 1; trail.additive = true; trail.emissive = 0.8f; trail.gravity = 0; trail.upward = 0;
			trail.color = PackRGBA(static_cast<uint32_t>(p.trail.r * 255), static_cast<uint32_t>(p.trail.g * 255), static_cast<uint32_t>(p.trail.b * 255));
			trail.speedMin = 0; trail.speedMax = 8; trail.lifeMin = 0.15f; trail.lifeMax = 0.3f;
			g->fx->Burst(pos.x, pos.y - s.z + 2, trail);

			bool dead = p.life <= 0.0f || g->map->SolidAt(pos.x, pos.y);
			if (!dead)
			{
				hurtQuery.each([&](flecs::entity t, const Position& tp, const Hurtbox& hb)
				{
					if (dead || hb.faction != p.targets) return;
					const float cy = tp.y + hb.offsetY;
					if (std::fabs(pos.x - tp.x) >= hb.halfW + p.radius || std::fabs(pos.y - s.z - cy) >= hb.halfH + p.radius) return;
					// pierce hits once
					for (uint8_t i = 0; i < p.hitCount; ++i) if (p.alreadyHit[i] == t.id()) return;
					if (p.hitCount < p.alreadyHit.size()) p.alreadyHit[p.hitCount++] = t.id();
					ApplyDamage(world, *g, t, p.damage, pos.x - vel.x * 0.05f, pos.y - vel.y * 0.05f, p.knockback, p.source);
					if (!p.pierce) dead = true;
				});
			}
			if (dead)
			{
				BurstDesc pop{}; pop.count = 12; pop.additive = true; pop.emissive = 1; pop.color = trail.color; pop.colorB = Col(0xffffff);
				pop.speedMin = 30; pop.speedMax = 90; pop.gravity = 0; pop.upward = 0; pop.lifeMax = 0.35f;
				g->fx->Burst(pos.x, pos.y - s.z, pop);
				e.destruct();
			}
		});

	// hitbox system
	world.system<Position, Hitbox>("Hitboxes")
		.each([g, &world, hurtQuery](flecs::entity e, Position& pos, Hitbox& hb)
		{
			const flecs::entity owner(world, hb.owner);
			const Position* op = owner.is_alive() ? owner.try_get<Position>() : nullptr;
			if (hb.followOwner && op) { pos.x = op->x + hb.offsetX; pos.y = op->y + hb.offsetY; }

			hurtQuery.each([&](flecs::entity t, const Position& tp, const Hurtbox& hurt)
			{
				if (hurt.faction != hb.targets || t.id() == hb.owner) return;
				const float cy = tp.y + hurt.offsetY;
				if (std::fabs(pos.x - tp.x) >= hb.halfW + hurt.halfW || std::fabs(pos.y - cy) >= hb.halfH + hurt.halfH) return;
				for (uint8_t i = 0; i < hb.hitCount; ++i) if (hb.alreadyHit[i] == t.id()) return;
				if (hb.hitCount < hb.alreadyHit.size()) hb.alreadyHit[hb.hitCount++] = t.id();

				ApplyDamage(world, *g, t, hb.damage, op ? op->x : pos.x, op ? op->y : pos.y, hb.knockback, hb.source);
				if (hb.hitstop) g->fx->Hitstop(hb.damage >= 4 ? 0.09f : 0.05f);
				BurstDesc s{}; s.count = 6; s.color = Col(0xffffff); s.additive = true; s.emissive = 1; s.gravity = 0; s.upward = 0;
				s.speedMin = 50; s.speedMax = 120; s.lifeMax = 0.18f;
				g->fx->Burst(tp.x, cy, s);
			});
			hb.life -= g->dt;
			if (hb.life <= 0.0f) e.destruct();
		});

	// health and death
	world.system<Health, const Position>("HealthAndDeath")
		.without<Dead>()
		.each([g, &world](flecs::entity e, Health& hp, const Position& pos)
		{
			hp.invuln = std::max(0.0f, hp.invuln - g->dt);
			hp.flash  = std::max(0.0f, hp.flash - g->dt);
			if (hp.hp > 0.0f || e.has<Player>()) return;

			const Enemy* en = e.try_get<Enemy>();
			EventLog("death kind {} elite {} at ({:.0f},{:.0f})", en ? static_cast<int>(en->kind) : -1, en ? en->elite : -1, pos.x, pos.y);
			e.add<Dead>();
			e.set<Lifetime>({ en && (en->kind == EnemyKind::Boss || en->elite >= 0) ? 1.6f : 0.7f, 0.5f });
			if (Animated* a = e.try_get_mut<Animated>()) { a->clip = AnimSet::Death; a->time = 0; }
			if (Velocity* v = e.try_get_mut<Velocity>()) *v = {};
			e.remove<Hurtbox>();
			e.remove<LightSource>();

			Progress& prog = g->progress;
			++prog.kills;
			PlaySfx(*g, Sfx::Death, 0.6f, pos.x);
			BurstDesc b{}; b.count = 24; b.color = Col(0x8d5bb5); b.colorB = Col(0x2b2135); b.speedMin = 30; b.speedMax = 100; b.lifeMax = 0.8f;
			g->fx->Burst(pos.x, pos.y - 8, b);
			if (!en) return;

			DropXP(world, *g, pos.x, pos.y - 4, en->xpReward);
			prog.essence += en->xpReward * 2;

			// bloodthirst heals
			if (hp.lastSource == Source_PlayerMelee && prog.Has(Skill_Bloodthirst) && g->playerEntity.is_alive())
			{
				Health& ph = g->playerEntity.get_mut<Health>();
				ph.hp = std::min(ph.max, ph.hp + 1.0f);
			}

			// side quest kills
			auto count = [&](QuestId q)
			{
				const size_t i = static_cast<size_t>(q);
				if (prog.quests[i] != QuestState::Active) return;
				if (++prog.questCount[i] >= GetQuest(q).target)
				{
					prog.quests[i] = QuestState::ReadyToTurnIn;
					Banner(*g, "QUEST COMPLETE", std::string(GetQuest(q).title) + " - return to the Elder");
					PlaySfx(*g, Sfx::UiConfirm, 0.8f);
				}
			};
			if (en->kind == EnemyKind::Goblin)   count(QuestId::CullGloomkin);
			if (en->kind == EnemyKind::Mushroom) count(QuestId::SilenceSpores);

			if (en->elite >= 0)
			{
				// guardian drops shard
				SpriteRender s{};
				s.image = g->shardIcon ? g->shardIcon : g->glow;
				if (s.image)
				{
					s.srcW = static_cast<int16_t>(s.image->Width()); s.srcH = static_cast<int16_t>(s.image->Height());
					s.pivotX = s.srcW * 0.5f; s.pivotY = static_cast<float>(s.srcH);
				}
				s.flags = SpriteFlag_Unlit; s.emissive = 1.0f; s.layer = 2; s.z = 8.0f;
				world.entity()
					.set<Position>({ pos.x, pos.y }).set<PrevPosition>({ pos.x, pos.y })
					.set<SpriteRender>(s)
					.set<MoonShard>({ en->elite, 0.0f })
					.set<LightSource>({ { 0.55f, 0.8f, 1.0f }, 90.0f, 1.3f, 20.0f, 0.1f, false, -10.0f });
				g->fx->Shake(6.0f);
				BurstDesc s2{}; s2.count = 80; s2.color = Col(0x8fb8d8); s2.colorB = Col(0xf4f0e8); s2.additive = true; s2.emissive = 1;
				s2.speedMin = 30; s2.speedMax = 160; s2.lifeMax = 1.2f;
				g->fx->Burst(pos.x, pos.y - 16, s2);
			}

			if (en->kind == EnemyKind::Boss)
			{
				g->bossDefeated = true;
				prog.bossDefeated = true;
				g->fx->Shake(10.0f);
				BurstDesc big{}; big.count = 160; big.color = Col(0xff5a36); big.colorB = Col(0xffd166); big.additive = true; big.emissive = 1;
				big.speedMin = 40; big.speedMax = 220; big.lifeMax = 1.4f;
				g->fx->Burst(pos.x, pos.y - 24, big);
			}
		});

	// xp orbs
	world.system<Position, Velocity, XPOrb>("XPOrbs")
		.each([g](flecs::entity e, Position& pos, Velocity& vel, XPOrb& orb)
		{
			const float dt = g->dt;
			orb.age += dt;
			pos.x += vel.x * dt; pos.y += vel.y * dt;
			vel.x *= std::exp(-4.0f * dt); vel.y *= std::exp(-4.0f * dt);

			const flecs::entity player = g->playerEntity;
			if (!player.is_alive() || orb.age < 0.35f) return;
			const Position& pp = player.get<Position>();
			float dx = pp.x - pos.x, dy = (pp.y - 7) - pos.y;
			const float d = Length(dx, dy);
			if (d < 70.0f)
			{
				Normalize(dx, dy);
				const float pull = 260.0f * (1.0f - d / 70.0f) + 60.0f;
				vel.x += dx * pull * dt * 6.0f; vel.y += dy * pull * dt * 6.0f;
			}
			if (d < 8.0f)
			{
				Progress& prog = g->progress;
				prog.xp += orb.amount;
				PlaySfx(*g, Sfx::Pickup, 0.35f);
				while (prog.xp >= prog.xpToNext)
				{
					prog.xp -= prog.xpToNext;
					++prog.level; ++prog.skillPoints;
					prog.xpToNext = static_cast<int>(prog.xpToNext * 1.4f);
					prog.maxHp += 2; prog.maxMana += 5;
					Health& hp = player.get_mut<Health>(); hp.max = prog.maxHp; hp.hp = hp.max;
					Player& pl = player.get_mut<Player>(); pl.maxMana = prog.maxMana; pl.mana = pl.maxMana;
					Banner(*g, "LEVEL UP", "A skill point awaits - press [TAB]");
					BurstDesc b{}; b.count = 40; b.color = Col(0x7dd3fc); b.colorB = Col(0xffffff); b.additive = true; b.emissive = 1;
					b.speedMin = 30; b.speedMax = 90; b.upward = 60; b.gravity = 40; b.lifeMax = 1.0f;
					g->fx->Burst(pp.x, pp.y - 6, b);
				}
				e.destruct();
			}
		});

	// moon shards
	world.system<Position, MoonShard>("MoonShards")
		.each([g](flecs::entity e, Position& pos, MoonShard& shard)
		{
			shard.age += g->dt;
			if (SpriteRender* s = e.try_get_mut<SpriteRender>()) s->z = 10.0f + std::sin(shard.age * 3.0f) * 3.0f;
			const flecs::entity player = g->playerEntity;
			if (!player.is_alive() || shard.age < 0.8f) return;
			const Position& pp = player.get<Position>();
			if (Length(pp.x - pos.x, pp.y - pos.y) > 14.0f) return;

			Progress& prog = g->progress;
			prog.shards[static_cast<size_t>(shard.zone)] = true;
			prog.questCount[static_cast<size_t>(QuestId::MoonShards)] = prog.ShardCount();
			prog.flags.insert("shard_new");
			g->lastShardZone = shard.zone;
			g->requestSave = true;
			Banner(*g, "MOON SHARD RECOVERED", std::format("{}  ({}/3)", ElderShardName(static_cast<Zone>(shard.zone)), prog.ShardCount()), 3.5f);
			PlaySfx(*g, Sfx::UiConfirm, 1.0f);
			g->fx->Shake(4.0f);
			BurstDesc b{}; b.count = 90; b.color = Col(0x8fb8d8); b.colorB = Col(0xffffff); b.additive = true; b.emissive = 1;
			b.speedMin = 20; b.speedMax = 120; b.upward = 80; b.gravity = -20; b.lifeMax = 1.5f;
			g->fx->Burst(pos.x, pos.y - 10, b);
			e.destruct();
		});

	// phantom afterimages
	world.system<const Position, Afterimage, SpriteRender>("Afterimages")
		.each([g, &world](flecs::entity e, const Position& pos, Afterimage& a, SpriteRender& s)
		{
			a.timer -= g->dt;
			s.tint = PackRGBA(120 * 2 / 3, 90 * 2 / 3, 200 * 2 / 3, static_cast<uint32_t>(std::clamp(a.timer / 0.35f, 0.0f, 1.0f) * 150));
			if (a.timer > 0.0f) return;
			Hitbox hb{}; hb.halfW = 20; hb.halfH = 16; hb.damage = 3; hb.knockback = 160; hb.targets = Faction::Enemy;
			hb.life = 0.06f; hb.source = Source_PlayerSpell; hb.hitstop = false;
			hb.owner = g->playerEntity.id();
			world.entity().set<Position>({ pos.x, pos.y - 12 }).set<Hitbox>(hb);
			BurstDesc b{}; b.count = 26; b.color = Col(0xb57fd1); b.colorB = Col(0xf4f0e8); b.additive = true; b.emissive = 1;
			b.speedMin = 40; b.speedMax = 120; b.gravity = 0; b.upward = 10; b.lifeMax = 0.4f;
			g->fx->Burst(pos.x, pos.y - 12, b);
			e.destruct();
		});

	// npc idle bob
	world.system<Npc, SpriteRender>("NpcIdle")
		.each([g](Npc& npc, SpriteRender& s)
		{
			npc.bob += g->dt;
			if (npc.kind == NpcKind::Elder) s.z = 3.0f + std::sin(npc.bob * 1.6f) * 2.0f; // spirit floats
		});

	// animation system
	world.system<Animated, SpriteRender>("Animate")
		.each([g](Animated& anim, SpriteRender& s)
		{
			if (!anim.set) return;
			const AnimSet::ClipId before = anim.clip;
			(void)before;
			anim.time += g->dt * anim.speed;
			const Clip& clip = anim.set->Get(anim.clip, anim.dir);
			if (!clip.Valid()) return;
			const int frame = clip.FrameAt(anim.time);
			s.image = clip.image;
			s.srcX  = static_cast<int16_t>(clip.FrameX(frame));
			s.srcY  = static_cast<int16_t>(clip.FrameY(frame));
			s.srcW  = static_cast<int16_t>(clip.frameW);
			s.srcH  = static_cast<int16_t>(clip.frameH);
			s.pivotX = clip.pivotX >= 0 ? clip.pivotX : clip.frameW * 0.5f;
			s.pivotY = clip.pivotY >= 0 ? clip.pivotY : static_cast<float>(clip.frameH - 1);
			const bool mirrored = anim.dir == Dir4::Left && !anim.set->clips[anim.clip][static_cast<int>(Dir4::Left)].Valid();
			s.flags = static_cast<uint16_t>((s.flags & ~SpriteFlag_FlipX) | (mirrored ? SpriteFlag_FlipX : 0));
		});

	// lifetime system
	world.system<Lifetime>("Lifetimes")
		.each([g](flecs::entity e, Lifetime& l)
		{
			l.left -= g->dt;
			if (l.left <= 0.0f) e.destruct();
		});
}

// render extraction

void vn::ExtractRenderables(flecs::world& world, GameContext& ctx, PEDrawList& list, float alpha)
{
	const float viewL = ctx.camX - 48, viewT = ctx.camY - 48;
	const float viewR = ctx.camX + ctx.engine->RenderWidth() + 48, viewB = ctx.camY + ctx.engine->RenderHeight() + 80;

	world.each([&](flecs::entity e, const Position& pos, const PrevPosition& prev, const SpriteRender& s)
	{
		if (!s.image) return;
		const float x = prev.x + (pos.x - prev.x) * alpha;
		const float y = prev.y + (pos.y - prev.y) * alpha;
		if (x < viewL || x > viewR || y < viewT || y > viewB) return;

		PESpriteCmd c{};
		c.image = s.image;
		c.srcX = s.srcX; c.srcY = s.srcY; c.srcW = s.srcW; c.srcH = s.srcH;
		c.scale = s.scale; c.rotation = s.rotation;
		c.x = x - s.pivotX * s.scale;
		c.y = y - s.pivotY * s.scale - s.z;
		c.sortY = y;
		c.layer = s.layer;
		c.flags = s.flags;
		c.tint = s.tint;
		c.emissive = s.emissive;

		// windup red pulse
		if (const Enemy* en = e.try_get<Enemy>(); en && en->state == AIState::Windup)
		{
			const float k = 0.5f + 0.5f * std::sin(en->stateTime * 28.0f);
			c.tint = PackRGBA(255, static_cast<uint32_t>(140 + 115 * (1.0f - k)), static_cast<uint32_t>(140 + 115 * (1.0f - k)));
			c.emissive = std::max(c.emissive, 0.35f * k);
		}
		if (const Health* hp = e.try_get<Health>())
		{
			if (hp->flash > 0.0f) { c.flags |= SpriteFlag_Flash; c.tint = 0xFFFFFFFFu; }
			else if (e.has<Player>() && hp->invuln > 0.0f && static_cast<int>(ctx.time * 20.0f) % 2 == 0) c.tint = PackRGBA(150, 150, 170, 160);
		}
		if (const Lifetime* lt = e.try_get<Lifetime>(); lt && lt->fadeFrom > 0.0f && lt->left < lt->fadeFrom)
		{
			const uint32_t a = static_cast<uint32_t>(std::clamp(lt->left / lt->fadeFrom, 0.0f, 1.0f) * 255.0f);
			c.tint = PackRGBA(PixelR(c.tint) * a / 255, PixelG(c.tint) * a / 255, PixelB(c.tint) * a / 255,
				(c.flags & SpriteFlag_Additive) ? 255u : PixelA(c.tint) * a / 255);
		}
		list.worldSprites.push_back(c);

		// contact shadow
		if (s.shadow && ctx.contactShadow && s.layer == 1)
		{
			const float w = std::max(8.0f, s.srcW * s.scale * 0.7f);
			PESpriteCmd sh{};
			sh.image = ctx.contactShadow; sh.srcW = 16; sh.srcH = 16;
			sh.scale = w / 16.0f;
			sh.x = x - w * 0.5f; sh.y = y - w * 0.2f;
			sh.layer = 0; sh.sortY = 1e8f;
			sh.flags = SpriteFlag_Unlit;
			// flatten into ellipse
			sh.srcY = 4; sh.srcH = 8; sh.y = y - w * 0.12f;
			list.worldSprites.push_back(sh);
		}
	});

	world.each([&](const Position& pos, const PrevPosition& prev, const LightSource& l)
	{
		const float x = prev.x + (pos.x - prev.x) * alpha;
		const float y = prev.y + (pos.y - prev.y) * alpha + l.offsetY;
		if (x < viewL - l.radius || x > viewR + l.radius || y < viewT - l.radius || y > viewB + l.radius) return;
		PELightCmd c{};
		c.x = x; c.y = y; c.radius = l.radius; c.intensity = l.intensity; c.color = l.color;
		c.height = l.height; c.flicker = l.flicker; c.castShadows = l.shadows; c.shadowStrength = l.shadowStrength;
		list.lights.push_back(c);
	});

	// orb lights and glow
	world.each([&](const Position& pos, const XPOrb&)
	{
		if (pos.x < viewL || pos.x > viewR || pos.y < viewT || pos.y > viewB) return;
		PELightCmd c{};
		c.x = pos.x; c.y = pos.y; c.radius = 22.0f; c.intensity = 0.6f; c.color = { 0.5f, 0.85f, 1.0f }; c.castShadows = false; c.height = 6;
		list.lights.push_back(c);
	});
}
