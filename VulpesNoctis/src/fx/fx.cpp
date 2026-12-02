// vulpes noctis mit license
#include "fx.h"

#include <algorithm>
#include <cmath>

using namespace pixel_engine;

namespace
{
	constexpr size_t kMaxParticles = 6000;
}

vn::Fx::Fx()
{
	m_particles.reserve(kMaxParticles);
}

void vn::Fx::Clear()
{
	m_particles.clear();
	m_numbers.clear();
	m_fShake = m_fHitstop = 0.0f;
}

void vn::Fx::Burst(float x, float y, const BurstDesc& d)
{
	std::uniform_real_distribution<float> u(0.0f, 1.0f);
	const float baseAngle = (d.dirX != 0.0f || d.dirY != 0.0f) ? std::atan2(d.dirY, d.dirX) : 0.0f;
	for (int i = 0; i < d.count && m_particles.size() < kMaxParticles; ++i)
	{
		const float a = (d.dirX != 0.0f || d.dirY != 0.0f) ? baseAngle + (u(m_rng) * 2.0f - 1.0f) * d.spread : u(m_rng) * 6.2831853f;
		const float sp = d.speedMin + (d.speedMax - d.speedMin) * u(m_rng);
		Particle p{};
		p.x = p.px = x; p.y = p.py = y; p.z = p.pz = 2.0f;
		p.vx = std::cos(a) * sp; p.vy = std::sin(a) * sp * 0.75f; // flatter on ground
		p.vz = d.upward * (0.5f + u(m_rng));
		p.life = p.maxLife = d.lifeMin + (d.lifeMax - d.lifeMin) * u(m_rng);
		p.gravity = d.gravity; p.drag = d.drag; p.size = d.size; p.emissive = d.emissive;
		p.color = (d.colorB != 0u && u(m_rng) < 0.5f) ? d.colorB : d.color;
		p.additive = d.additive;
		m_particles.push_back(p);
	}
}

void vn::Fx::Number(float x, float y, const std::string& text, PEPixel color, int scale)
{
	std::uniform_real_distribution<float> u(-6.0f, 6.0f);
	m_numbers.push_back({ x + u(m_rng), y, y, -38.0f, 0.8f, text, color, scale });
}

bool vn::Fx::ConsumeHitstop(float dt)
{
	if (m_fHitstop <= 0.0f) return false;
	m_fHitstop -= dt;
	return true;
}

void vn::Fx::Update(float dt)
{
	for (auto& p : m_particles)
	{
		p.px = p.x; p.py = p.y; p.pz = p.z;
		const float damp = std::exp(-p.drag * dt);
		p.vx *= damp; p.vy *= damp;
		p.vz -= p.gravity * dt;
		p.x += p.vx * dt; p.y += p.vy * dt; p.z += p.vz * dt;
		if (p.z < 0.0f) { p.z = 0.0f; p.vz *= -0.3f; p.vx *= 0.6f; p.vy *= 0.6f; }
		p.life -= dt;
	}
	std::erase_if(m_particles, [](const Particle& p) { return p.life <= 0.0f; });

	for (auto& n : m_numbers)
	{
		n.py = n.y;
		n.y += n.vy * dt;
		n.vy += 60.0f * dt;
		n.life -= dt;
	}
	std::erase_if(m_numbers, [](const Floating& n) { return n.life <= 0.0f; });

	m_fShake = std::max(0.0f, m_fShake - dt * 18.0f);
}

void vn::Fx::ShakeOffset(float time, float& ox, float& oy) const
{
	// smooth noise shake
	ox = std::sin(time * 71.0f) * std::cos(time * 23.0f) * m_fShake;
	oy = std::cos(time * 59.0f) * std::sin(time * 31.0f) * m_fShake;
}

void vn::Fx::Draw(PEDrawList& list, const PEImage* pixel, const PEFont& font, float alpha) const
{
	for (const auto& p : m_particles)
	{
		const float x = p.px + (p.x - p.px) * alpha;
		const float y = p.py + (p.y - p.py) * alpha;
		const float z = p.pz + (p.z - p.pz) * alpha;
		const float fade = std::clamp(p.life / (p.maxLife * 0.4f), 0.0f, 1.0f);

		PESpriteCmd s{};
		s.image = pixel; s.srcW = 1; s.srcH = 1;
		s.x = x; s.y = y - z;
		s.scale = p.size;
		s.layer = 2;
		s.sortY = y;
		s.emissive = p.emissive;
		const uint32_t a = static_cast<uint32_t>(fade * 255.0f);
		s.tint = PackRGBA(PixelR(p.color) * a / 255, PixelG(p.color) * a / 255, PixelB(p.color) * a / 255, p.additive ? 255u : a);
		s.flags = p.additive ? (SpriteFlag_Additive | SpriteFlag_Unlit) : (p.emissive > 0.0f ? SpriteFlag_Unlit : SpriteFlag_None);
		list.worldSprites.push_back(s);
	}

	for (const auto& n : m_numbers)
	{
		PETextStyle style{};
		style.color = n.color;
		style.scale = n.scale;
		style.align = PETextAlign::Center;
		style.layer = 3;
		const float y = n.py + (n.y - n.py) * alpha;
		font.DrawWorld(list, n.text, n.x, y, style, 1e9f);
	}
}
