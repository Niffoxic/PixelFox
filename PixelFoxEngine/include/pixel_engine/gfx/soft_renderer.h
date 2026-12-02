// pixelfox by niffoxic mit
#pragma once

#include <cstdint>
#include <vector>

#include "draw_list.h"
#include "pixel_engine/jobs/job_system.h"

namespace pixel_engine
{
	struct PERenderStats
	{
		double binMs{ 0.0 };
		double geometryMs{ 0.0 };
		double shadowMs{ 0.0 };
		double lightingMs{ 0.0 };
		double bloomMs{ 0.0 };
		double compositeMs{ 0.0 };
		double uiMs{ 0.0 };
		double crtMs{ 0.0 };
		double totalMs{ 0.0 };
		uint32_t sprites{ 0 };
		uint32_t visibleSprites{ 0 };
		uint32_t lights{ 0 };
		uint32_t tiles{ 0 };
		uint32_t threads{ 0 };
	};

	// tile based software renderer
	class PESoftRenderer final
	{
	public:
		static constexpr int kTileW = 64;
		static constexpr int kTileH = 40;
		static constexpr int kShadowRays = 360;
		static constexpr int kCrtScale = 3;

		PESoftRenderer(PEJobSystem& jobs, int width, int height);

		void Render(const PEDrawList& list);

		const PEPixel* Output() const noexcept;
		int OutputWidth () const noexcept;
		int OutputHeight() const noexcept;

		int Width () const noexcept { return m_nWidth; }
		int Height() const noexcept { return m_nHeight; }

		const PERenderStats& Stats() const noexcept { return m_stats; }

	private:
		struct ScreenRect { int x0, y0, x1, y1; };
		struct Plane3 { std::vector<float> r, g, b; void Resize(size_t n) { r.assign(n, 0.f); g.assign(n, 0.f); b.assign(n, 0.f); } };

		enum class Target { World, UI };

		void BinPass();
		void GeometryPass();
		void ShadowPass();
		void LightingPass();
		void BloomPass();
		void CompositePass();
		void UIPass();
		void CrtPass();

		ScreenRect SpriteRect(const PESpriteCmd& s, float camX, float camY) const;
		void DrawSprite(const PESpriteCmd& s, const ScreenRect& rect, const ScreenRect& clip, Target target);
		void DrawRect(const PERectCmd& r, const ScreenRect& clip);
		float ShadowVisibility(uint32_t lightIndex, float dx, float dy, float dist, bool insideOccluder) const;

		void ForEachTile(const std::function<void(const ScreenRect&, uint32_t tileIndex)>& fn);

	private:
		PEJobSystem& m_jobs;
		int m_nWidth { 0 };
		int m_nHeight{ 0 };
		int m_nTilesX{ 0 };
		int m_nTilesY{ 0 };

		const PEDrawList* m_pList{ nullptr };
		float m_fCamX{ 0.0f };
		float m_fCamY{ 0.0f };

		// g buffer
		std::vector<PEPixel> m_albedo;
		std::vector<PEPixel> m_normal;      // packed normal alpha lit flag
		std::vector<uint8_t> m_emissive;
		Plane3               m_hdr;
		std::vector<float>   m_vignette;
		float                m_fVignetteBuilt{ -1.0f };

		// quarter res bloom
		int    m_nBloomW{ 0 }, m_nBloomH{ 0 };
		Plane3 m_bloomA, m_bloomB;

		// output buffers
		std::vector<PEPixel> m_ldr;
		std::vector<PEPixel> m_crt;
		bool                 m_bCrtFrame{ false };

		// per frame scratch
		std::vector<uint32_t>              m_order;
		std::vector<ScreenRect>            m_rects;
		std::vector<std::vector<uint32_t>> m_bins;
		std::vector<float>                 m_lightIntensity;
		std::vector<std::vector<float>>    m_shadowMaps;   // per light occluder distances

		PERenderStats m_stats{};
	};
} // namespace pixel engine
