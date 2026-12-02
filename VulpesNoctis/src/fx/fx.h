// vulpes noctis mit license
#pragma once

#include <random>
#include <string>
#include <vector>

#include "pixel_engine/gfx/draw_list.h"
#include "pixel_engine/gfx/font.h"

namespace vn
{
	using pixel_engine::PEColor;
	using pixel_engine::PEPixel;

	struct BurstDesc
	{
		int     count{ 8 };
		PEPixel color{ 0xFFFFFFFFu };
		PEPixel colorB{ 0u }; // optional second colour
		float   speedMin{ 20 }, speedMax{ 80 };
		float   lifeMin{ 0.3f }, lifeMax{ 0.6f };
		float   upward{ 30 }; // initial vertical speed
		float   gravity{ 120 };
		float   drag{ 3.0f };
		float   size{ 1 };
		float   emissive{ 0 };
		bool    additive{ false };
		float   dirX{ 0 }, dirY{ 0 }; // bias direction
		float   spread{ 3.14159f }; // half angle spread
	};

	// particles shake and hitstop
	class Fx final
	{
	public:
		Fx();

		void Burst(float x, float y, const BurstDesc& d);
		void Number(float x, float y, const std::string& text, PEPixel color, int scale = 1);
		void Shake(float amount) { m_fShake = std::max(m_fShake, amount); }
		void Hitstop(float seconds) { m_fHitstop = std::max(m_fHitstop, seconds); }
		void Clear();

		// true during hitstop
		bool ConsumeHitstop(float dt);
		void Update(float dt);

		void ShakeOffset(float time, float& ox, float& oy) const;
		void Draw(pixel_engine::PEDrawList& list, const pixel_engine::PEImage* pixel, const pixel_engine::PEFont& font, float alpha) const;

		size_t ParticleCount() const noexcept { return m_particles.size(); }

	private:
		struct Particle
		{
			float x, y, z, px, py, pz;
			float vx, vy, vz;
			float life, maxLife;
			float gravity, drag, size, emissive;
			PEPixel color;
			bool additive;
		};
		struct Floating
		{
			float x, y, py, vy, life;
			std::string text;
			PEPixel color;
			int scale;
		};

		std::vector<Particle> m_particles;
		std::vector<Floating> m_numbers;
		std::mt19937 m_rng{ 12345 };
		float m_fShake{ 0 };
		float m_fHitstop{ 0 };
	};
} // namespace vn
