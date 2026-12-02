// pixelfox by niffoxic mit
#include "pch.h"
#include "soft_renderer.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <numbers>

#include "simd.h"

namespace
{
	using Clock = std::chrono::steady_clock;

	inline double MsSince(Clock::time_point t) noexcept
	{
		return std::chrono::duration<double, std::milli>(Clock::now() - t).count();
	}

	inline uint32_t Div255(uint32_t v) noexcept { return (v + 128u + ((v + 128u) >> 8)) >> 8; }

	inline pixel_engine::PEPixel Over(pixel_engine::PEPixel dst, pixel_engine::PEPixel src) noexcept
	{
		using namespace pixel_engine;
		const uint32_t a = PixelA(src);
		if (a == 255u) return src;
		if (a == 0u)   return dst;
		const uint32_t ia = 255u - a;
		return PackRGBA(
			PixelR(src) + Div255(PixelR(dst) * ia),
			PixelG(src) + Div255(PixelG(dst) * ia),
			PixelB(src) + Div255(PixelB(dst) * ia),
			a + Div255(PixelA(dst) * ia));
	}

	inline pixel_engine::PEPixel Modulate(pixel_engine::PEPixel p, pixel_engine::PEPixel tint) noexcept
	{
		using namespace pixel_engine;
		return PackRGBA(
			Div255(PixelR(p) * PixelR(tint)),
			Div255(PixelG(p) * PixelG(tint)),
			Div255(PixelB(p) * PixelB(tint)),
			Div255(PixelA(p) * PixelA(tint)));
	}

	inline pixel_engine::PEPixel AddSat(pixel_engine::PEPixel dst, pixel_engine::PEPixel src) noexcept
	{
		using namespace pixel_engine;
		return PackRGBA(
			std::min(255u, PixelR(dst) + PixelR(src)),
			std::min(255u, PixelG(dst) + PixelG(src)),
			std::min(255u, PixelB(dst) + PixelB(src)),
			PixelA(dst));
	}

	// cheap approximate atan2
	inline float FastAtan2(float y, float x) noexcept
	{
		constexpr float pi = std::numbers::pi_v<float>;
		const float ax = std::fabs(x), ay = std::fabs(y);
		const float mx = std::max(ax, ay), mn = std::min(ax, ay);
		if (mx == 0.0f) return 0.0f;
		const float a = mn / mx;
		const float s = a * a;
		float r = ((-0.0464964749f * s + 0.15931422f) * s - 0.327622764f) * s * a + a;
		if (ay > ax) r = pi * 0.5f - r;
		if (x < 0.0f) r = pi - r;
		if (y < 0.0f) r = -r;
		return r;
	}

	inline float Flicker(float t, uint32_t i) noexcept
	{
		const float fi = static_cast<float>(i);
		return 0.5f + 0.5f * std::sin(t * 13.0f + fi * 1.7f) * std::sin(t * 7.3f + fi * 3.1f + 0.4f * std::sin(t * 2.1f));
	}

	constexpr float kBloomWeights[5] = { 0.2270270270f, 0.1945945946f, 0.1216216216f, 0.0540540541f, 0.0162162162f };
}

pixel_engine::PESoftRenderer::PESoftRenderer(PEJobSystem& jobs, int width, int height)
	: m_jobs(jobs), m_nWidth(width), m_nHeight(height)
{
	const size_t n = static_cast<size_t>(width) * height;
	m_albedo.assign(n, 0u);
	m_normal.assign(n, 0u);
	m_emissive.assign(n, 0u);
	m_hdr.Resize(n);
	m_vignette.assign(n, 1.0f);
	m_ldr.assign(n, 0u);

	m_nTilesX = (width  + kTileW - 1) / kTileW;
	m_nTilesY = (height + kTileH - 1) / kTileH;
	m_bins.resize(static_cast<size_t>(m_nTilesX) * m_nTilesY);

	m_nBloomW = (width  + 3) / 4;
	m_nBloomH = (height + 3) / 4;
	m_bloomA.Resize(static_cast<size_t>(m_nBloomW) * m_nBloomH);
	m_bloomB.Resize(static_cast<size_t>(m_nBloomW) * m_nBloomH);
}

const pixel_engine::PEPixel* pixel_engine::PESoftRenderer::Output() const noexcept
{
	return m_bCrtFrame ? m_crt.data() : m_ldr.data();
}

int pixel_engine::PESoftRenderer::OutputWidth() const noexcept  { return m_bCrtFrame ? m_nWidth  * kCrtScale : m_nWidth; }
int pixel_engine::PESoftRenderer::OutputHeight() const noexcept { return m_bCrtFrame ? m_nHeight * kCrtScale : m_nHeight; }

void pixel_engine::PESoftRenderer::ForEachTile(const std::function<void(const ScreenRect&, uint32_t)>& fn)
{
	const uint32_t count = static_cast<uint32_t>(m_nTilesX * m_nTilesY);
	m_jobs.ParallelFor(count, [&](uint32_t t, uint32_t)
	{
		const int tx = static_cast<int>(t) % m_nTilesX;
		const int ty = static_cast<int>(t) / m_nTilesX;
		const ScreenRect r
		{
			tx * kTileW, ty * kTileH,
			std::min((tx + 1) * kTileW, m_nWidth),
			std::min((ty + 1) * kTileH, m_nHeight)
		};
		fn(r, t);
	});
}

void pixel_engine::PESoftRenderer::Render(const PEDrawList& list)
{
	const auto frameStart = Clock::now();

	m_pList = &list;
	m_fCamX = std::round(list.cameraX);
	m_fCamY = std::round(list.cameraY);
	m_stats = {};
	m_stats.sprites = static_cast<uint32_t>(list.worldSprites.size());
	m_stats.lights  = static_cast<uint32_t>(list.lights.size());
	m_stats.tiles   = static_cast<uint32_t>(m_nTilesX * m_nTilesY);
	m_stats.threads = m_jobs.GetThreadCount();

	auto t = Clock::now();
	BinPass();       m_stats.binMs = MsSince(t);       t = Clock::now();
	GeometryPass();  m_stats.geometryMs = MsSince(t);  t = Clock::now();
	ShadowPass();    m_stats.shadowMs = MsSince(t);    t = Clock::now();
	LightingPass();  m_stats.lightingMs = MsSince(t);  t = Clock::now();
	BloomPass();     m_stats.bloomMs = MsSince(t);     t = Clock::now();
	CompositePass(); m_stats.compositeMs = MsSince(t); t = Clock::now();
	UIPass();        m_stats.uiMs = MsSince(t);        t = Clock::now();

	m_bCrtFrame = list.post.crt;
	if (m_bCrtFrame) { CrtPass(); m_stats.crtMs = MsSince(t); }

	m_stats.totalMs = MsSince(frameStart);
	m_pList = nullptr;
}

// pass 1 bin

pixel_engine::PESoftRenderer::ScreenRect
pixel_engine::PESoftRenderer::SpriteRect(const PESpriteCmd& s, float camX, float camY) const
{
	const float w = s.srcW * s.scale;
	const float h = s.srcH * s.scale;
	const float x = std::round(s.x - camX);
	const float y = std::round(s.y - camY);

	if (s.rotation == 0.0f)
	{
		return { static_cast<int>(x), static_cast<int>(y),
				 static_cast<int>(x + std::round(w)), static_cast<int>(y + std::round(h)) };
	}

	// rotated rect bounding box
	const float cx = x + w * 0.5f, cy = y + h * 0.5f;
	const float c = std::fabs(std::cos(s.rotation)), sn = std::fabs(std::sin(s.rotation));
	const float hw = (w * c + h * sn) * 0.5f, hh = (w * sn + h * c) * 0.5f;
	return { static_cast<int>(std::floor(cx - hw)), static_cast<int>(std::floor(cy - hh)),
			 static_cast<int>(std::ceil(cx + hw)) + 1, static_cast<int>(std::ceil(cy + hh)) + 1 };
}

void pixel_engine::PESoftRenderer::BinPass()
{
	const auto& sprites = m_pList->worldSprites;
	const uint32_t n = static_cast<uint32_t>(sprites.size());

	m_order.resize(n);
	for (uint32_t i = 0; i < n; ++i) m_order[i] = i;
	std::stable_sort(m_order.begin(), m_order.end(), [&](uint32_t a, uint32_t b)
	{
		if (sprites[a].layer != sprites[b].layer) return sprites[a].layer < sprites[b].layer;
		return sprites[a].sortY < sprites[b].sortY;
	});

	m_rects.resize(n);
	uint32_t visible = 0;
	for (uint32_t i = 0; i < n; ++i)
	{
		const PESpriteCmd& s = sprites[i];
		// drop out of bounds source
		const bool valid = s.image && s.srcW > 0 && s.srcH > 0 && s.srcX >= 0 && s.srcY >= 0 &&
			s.srcX + s.srcW <= s.image->Width() && s.srcY + s.srcH <= s.image->Height() && s.scale > 0.0f;
		m_rects[i] = valid ? SpriteRect(s, m_fCamX, m_fCamY) : ScreenRect{ 0, 0, 0, 0 };
		const ScreenRect& r = m_rects[i];
		if (r.x1 > 0 && r.y1 > 0 && r.x0 < m_nWidth && r.y0 < m_nHeight && r.x1 > r.x0) ++visible;
	}
	m_stats.visibleSprites = visible;

	ForEachTile([&](const ScreenRect& tile, uint32_t ti)
	{
		auto& bin = m_bins[ti];
		bin.clear();
		for (uint32_t idx : m_order)
		{
			const ScreenRect& r = m_rects[idx];
			if (r.x1 > tile.x0 && r.x0 < tile.x1 && r.y1 > tile.y0 && r.y0 < tile.y1)
				bin.push_back(idx);
		}
	});
}

// pass 2 geometry

void pixel_engine::PESoftRenderer::DrawSprite(const PESpriteCmd& s, const ScreenRect& rect, const ScreenRect& clip, Target target)
{
	const int x0 = std::max(rect.x0, clip.x0), x1 = std::min(rect.x1, clip.x1);
	const int y0 = std::max(rect.y0, clip.y0), y1 = std::min(rect.y1, clip.y1);
	if (x0 >= x1 || y0 >= y1) return;

	const PEImage& img = *s.image;
	const bool world      = target == Target::World;
	PEPixel*   color      = world ? m_albedo.data() : m_ldr.data();
	const bool flipX      = (s.flags & SpriteFlag_FlipX) != 0;
	const bool flipY      = (s.flags & SpriteFlag_FlipY) != 0;
	const bool additive   = (s.flags & SpriteFlag_Additive) != 0;
	const bool flash      = (s.flags & SpriteFlag_Flash) != 0;
	const bool unlit      = (s.flags & SpriteFlag_Unlit) != 0;
	const bool plainTint  = s.tint == 0xFFFFFFFFu;
	const bool hasNormals = world && img.HasNormals();
	const uint8_t emissive = static_cast<uint8_t>(std::clamp(s.emissive, 0.0f, 1.0f) * 255.0f);
	const PEPixel flatNormal = PackRGBA(128, 128, 255, unlit ? 0 : 255);

	auto writeExtras = [&](size_t di, uint32_t a, PEPixel n)
	{
		if (!world) return;
		if (additive)
		{
			m_emissive[di] = std::max(m_emissive[di], static_cast<uint8_t>(Div255(emissive * a)));
			return;
		}
		if (a < 128u) return;
		m_emissive[di] = emissive;
		m_normal[di]   = n;
	};

	auto shade = [&](PEPixel src) -> PEPixel
	{
		if (flash)
		{
			const uint32_t a = Div255(PixelA(src) * PixelA(s.tint));
			return PackRGBA(Div255(PixelR(s.tint) * a), Div255(PixelG(s.tint) * a), Div255(PixelB(s.tint) * a), a);
		}
		return plainTint ? src : Modulate(src, s.tint);
	};

	auto normalFor = [&](int sx, int sy) -> PEPixel
	{
		if (!hasNormals) return flatNormal;
		PEPixel n = img.NormalRow(sy)[sx];
		uint32_t nx = PixelR(n), ny = PixelG(n);
		if (flipX) nx = 256u - std::min(nx, 255u);
		if (flipY) ny = 256u - std::min(ny, 255u);
		return PackRGBA(nx, ny, PixelB(n), unlit ? 0 : 255);
	};

	// fast path avx2 span
	if (s.rotation == 0.0f && s.scale == 1.0f && !flipX && !flipY && plainTint && !additive && !flash)
	{
		for (int y = y0; y < y1; ++y)
		{
			const int sy = s.srcY + (y - rect.y0);
			const PEPixel* src = img.Row(sy) + s.srcX + (x0 - rect.x0);
			const size_t   di  = static_cast<size_t>(y) * m_nWidth + x0;
			simd::BlendOver(color + di, src, x1 - x0);

			if (world)
			{
				for (int x = 0; x < x1 - x0; ++x)
				{
					const uint32_t a = PixelA(src[x]);
					if (a >= 128u) writeExtras(di + x, a, normalFor(s.srcX + (x0 - rect.x0) + x, sy));
				}
			}
		}
		return;
	}

	if (s.rotation == 0.0f)
	{
		const float inv = 1.0f / s.scale;
		for (int y = y0; y < y1; ++y)
		{
			int ly = static_cast<int>((y - rect.y0 + 0.5f) * inv);
			ly = std::min(ly, s.srcH - 1);
			const int sy = s.srcY + (flipY ? (s.srcH - 1 - ly) : ly);
			const PEPixel* srcRow = img.Row(sy);
			size_t di = static_cast<size_t>(y) * m_nWidth + x0;
			for (int x = x0; x < x1; ++x, ++di)
			{
				int lx = static_cast<int>((x - rect.x0 + 0.5f) * inv);
				lx = std::min(lx, s.srcW - 1);
				const int sx = s.srcX + (flipX ? (s.srcW - 1 - lx) : lx);
				const PEPixel src = shade(srcRow[sx]);
				const uint32_t a = PixelA(src);
				if (a == 0u && !additive) continue;
				color[di] = additive ? AddSat(color[di], src) : Over(color[di], src);
				writeExtras(di, PixelA(srcRow[sx]), normalFor(sx, sy));
			}
		}
		return;
	}

	// rotated inverse map pixels
	const float w  = s.srcW * s.scale, h = s.srcH * s.scale;
	const float cx = std::round(s.x - m_fCamX) + w * 0.5f;
	const float cy = std::round(s.y - m_fCamY) + h * 0.5f;
	const float c  = std::cos(-s.rotation) / s.scale, sn = std::sin(-s.rotation) / s.scale;
	for (int y = y0; y < y1; ++y)
	{
		size_t di = static_cast<size_t>(y) * m_nWidth + x0;
		const float py = y + 0.5f - cy;
		for (int x = x0; x < x1; ++x, ++di)
		{
			const float px = x + 0.5f - cx;
			const float lxF = px * c - py * sn + s.srcW * 0.5f;
			const float lyF = px * sn + py * c + s.srcH * 0.5f;
			if (lxF < 0.0f || lyF < 0.0f || lxF >= s.srcW || lyF >= s.srcH) continue;
			const int lx = static_cast<int>(lxF), ly = static_cast<int>(lyF);
			const int sx = s.srcX + (flipX ? (s.srcW - 1 - lx) : lx);
			const int sy = s.srcY + (flipY ? (s.srcH - 1 - ly) : ly);
			const PEPixel raw = img.Row(sy)[sx];
			const PEPixel src = shade(raw);
			if (PixelA(src) == 0u && !additive) continue;
			color[di] = additive ? AddSat(color[di], src) : Over(color[di], src);
			writeExtras(di, PixelA(raw), normalFor(sx, sy));
		}
	}
}

void pixel_engine::PESoftRenderer::GeometryPass()
{
	const PEPixel clear = m_pList->clearColor;
	const PEPixel flatLit = PackRGBA(128, 128, 255, 255);
	const auto& sprites = m_pList->worldSprites;

	ForEachTile([&](const ScreenRect& tile, uint32_t ti)
	{
		for (int y = tile.y0; y < tile.y1; ++y)
		{
			const size_t row = static_cast<size_t>(y) * m_nWidth;
			simd::Fill(m_albedo.data() + row + tile.x0, clear, tile.x1 - tile.x0);
			simd::Fill(m_normal.data() + row + tile.x0, flatLit, tile.x1 - tile.x0);
			std::fill_n(m_emissive.data() + row + tile.x0, tile.x1 - tile.x0, uint8_t{ 0 });
		}

		for (uint32_t idx : m_bins[ti])
			DrawSprite(sprites[idx], m_rects[idx], tile, Target::World);
	});
}

// pass 3 shadows

void pixel_engine::PESoftRenderer::ShadowPass()
{
	const auto& lights = m_pList->lights;
	const PEShadowGrid& grid = m_pList->shadowGrid;
	const uint32_t n = static_cast<uint32_t>(lights.size());

	m_lightIntensity.resize(n);
	for (uint32_t i = 0; i < n; ++i)
	{
		const PELightCmd& l = lights[i];
		m_lightIntensity[i] = l.intensity * (1.0f - l.flicker * Flicker(m_pList->time, i));
	}

	if (m_shadowMaps.size() < n) m_shadowMaps.resize(n);
	const bool enabled = m_pList->post.shadows && grid.cells && grid.width > 0 && grid.height > 0;
	if (!enabled) return;

	auto blocked = [&](float wx, float wy) -> bool
	{
		const int cx = static_cast<int>(std::floor((wx - grid.originX) / grid.cellSize));
		const int cy = static_cast<int>(std::floor((wy - grid.originY) / grid.cellSize));
		if (cx < 0 || cy < 0 || cx >= grid.width || cy >= grid.height) return false;
		return grid.cells[static_cast<size_t>(cy) * grid.width + cx] != 0u;
	};

	m_jobs.ParallelFor(n, [&](uint32_t i, uint32_t)
	{
		const PELightCmd& l = lights[i];
		auto& map = m_shadowMaps[i];
		map.assign(kShadowRays, l.radius);
		if (!l.castShadows) return;

		// skip blocked start cells
		const float step = grid.cellSize * 0.5f;
		for (int r = 0; r < kShadowRays; ++r)
		{
			const float angle = (static_cast<float>(r) + 0.5f) / kShadowRays * 2.0f * std::numbers::pi_v<float> - std::numbers::pi_v<float>;
			const float dx = std::cos(angle), dy = std::sin(angle);
			bool leftStart = !blocked(l.x, l.y);
			for (float d = step; d < l.radius; d += step)
			{
				const bool b = blocked(l.x + dx * d, l.y + dy * d);
				if (!leftStart) { leftStart = !b; continue; }
				if (b) { map[r] = d; break; }
			}
		}
	});
}

float pixel_engine::PESoftRenderer::ShadowVisibility(uint32_t li, float dx, float dy, float dist, bool insideOccluder) const
{
	const auto& map = m_shadowMaps[li];
	const float angle = FastAtan2(-dy, -dx); // light to pixel direction
	float f = (angle + std::numbers::pi_v<float>) / (2.0f * std::numbers::pi_v<float>) * kShadowRays - 0.5f;
	const int r0 = static_cast<int>(std::floor(f));
	const float frac = f - r0;

	auto sample = [&](int r)
	{
		r = (r % kShadowRays + kShadowRays) % kShadowRays;
		// reached wall faces stay lit
		const float occ = map[r] + (insideOccluder ? 10.0f : 0.0f);
		constexpr float soft = 6.0f;
		return std::clamp((occ + soft - dist) / soft, 0.0f, 1.0f);
	};

	// soft penumbra filter
	const float a = sample(r0 - 1), b = sample(r0), c = sample(r0 + 1), d = sample(r0 + 2);
	return (a * (1.0f - frac) + b + c + d * frac) / 3.0f;
}

// pass 4 lighting

void pixel_engine::PESoftRenderer::LightingPass()
{
	const auto& lights = m_pList->lights;
	const PEShadowGrid& grid = m_pList->shadowGrid;
	const bool lightingOn = m_pList->post.lighting;
	const bool shadowsOn  = m_pList->post.shadows && grid.cells && grid.width > 0;
	const PEColor amb = lightingOn ? m_pList->ambient : PEColor{ 1.0f, 1.0f, 1.0f };
	constexpr float inv255 = 1.0f / 255.0f;
	constexpr float kEmissiveBoost = 2.5f;

	ForEachTile([&](const ScreenRect& tile, uint32_t)
	{
		// lights touching this tile
		uint32_t local[64];
		uint32_t localCount = 0;
		if (lightingOn)
		{
			for (uint32_t i = 0; i < lights.size() && localCount < 64; ++i)
			{
				const PELightCmd& l = lights[i];
				const float lx = l.x - m_fCamX, ly = l.y - m_fCamY;
				const float nx = std::clamp(lx, static_cast<float>(tile.x0), static_cast<float>(tile.x1));
				const float ny = std::clamp(ly, static_cast<float>(tile.y0), static_cast<float>(tile.y1));
				if ((nx - lx) * (nx - lx) + (ny - ly) * (ny - ly) < l.radius * l.radius && m_lightIntensity[i] > 0.0f)
					local[localCount++] = i;
			}
		}

		for (int y = tile.y0; y < tile.y1; ++y)
		{
			const size_t row = static_cast<size_t>(y) * m_nWidth;
			const float wy = y + 0.5f + m_fCamY;
			for (int x = tile.x0; x < tile.x1; ++x)
			{
				const size_t i = row + x;
				const PEPixel al = m_albedo[i];
				const float ar = PixelR(al) * inv255, ag = PixelG(al) * inv255, ab = PixelB(al) * inv255;
				const PEPixel nm = m_normal[i];
				const float e = m_emissive[i] * inv255 * kEmissiveBoost;

				if (PixelA(nm) == 0u)
				{
					m_hdr.r[i] = ar * (1.0f + e); m_hdr.g[i] = ag * (1.0f + e); m_hdr.b[i] = ab * (1.0f + e);
					continue;
				}

				float lr = amb.r, lg = amb.g, lb = amb.b;
				if (localCount)
				{
					const float nx = (static_cast<float>(PixelR(nm)) - 128.0f) / 127.0f;
					const float ny = (static_cast<float>(PixelG(nm)) - 128.0f) / 127.0f;
					const float nz = (static_cast<float>(PixelB(nm)) - 128.0f) / 127.0f;
					const float wx = x + 0.5f + m_fCamX;

					bool inside = false;
					if (shadowsOn)
					{
						const int cx = static_cast<int>(std::floor((wx - grid.originX) / grid.cellSize));
						const int cy = static_cast<int>(std::floor((wy - grid.originY) / grid.cellSize));
						inside = cx >= 0 && cy >= 0 && cx < grid.width && cy < grid.height &&
							grid.cells[static_cast<size_t>(cy) * grid.width + cx] != 0u;
					}

					for (uint32_t k = 0; k < localCount; ++k)
					{
						const uint32_t li = local[k];
						const PELightCmd& l = lights[li];
						const float dx = l.x - wx, dy = l.y - wy;
						const float d2 = dx * dx + dy * dy;
						const float r2 = l.radius * l.radius;
						if (d2 >= r2) continue;

						const float falloff = 1.0f - d2 / r2;
						const float atten = falloff * falloff;
						const float len = std::sqrt(d2 + l.height * l.height);
						const float ndl = (nx * dx + ny * dy + nz * l.height) / len;
						const float diffuse = std::max(ndl, 0.0f) * 0.75f + 0.25f;

						float vis = 1.0f;
						if (shadowsOn && l.castShadows) vis = 1.0f - l.shadowStrength * (1.0f - ShadowVisibility(li, dx, dy, std::sqrt(d2), inside));

						const float k2 = m_lightIntensity[li] * atten * diffuse * vis;
						lr += l.color.r * k2; lg += l.color.g * k2; lb += l.color.b * k2;
					}
				}

				m_hdr.r[i] = ar * (lr + e);
				m_hdr.g[i] = ag * (lg + e);
				m_hdr.b[i] = ab * (lb + e);
			}
		}
	});
}

// pass 5 bloom

void pixel_engine::PESoftRenderer::BloomPass()
{
	const PEPostSettings& post = m_pList->post;
	if (post.bloomIntensity <= 0.0f) return;

	const float threshold = post.bloomThreshold;
	const int bw = m_nBloomW, bh = m_nBloomH;

	// downsample and bright pass
	m_jobs.ParallelFor(static_cast<uint32_t>(bh), [&](uint32_t by, uint32_t)
	{
		for (int bx = 0; bx < bw; ++bx)
		{
			float r = 0, g = 0, b = 0;
			int count = 0;
			for (int y = static_cast<int>(by) * 4; y < std::min(static_cast<int>(by) * 4 + 4, m_nHeight); ++y)
				for (int x = bx * 4; x < std::min(bx * 4 + 4, m_nWidth); ++x)
				{
					const size_t i = static_cast<size_t>(y) * m_nWidth + x;
					r += m_hdr.r[i]; g += m_hdr.g[i]; b += m_hdr.b[i];
					++count;
				}
			const float inv = 1.0f / std::max(count, 1);
			r *= inv; g *= inv; b *= inv;
			const float lum = std::max(r, std::max(g, b));
			const float knee = std::max(lum - threshold, 0.0f);
			const float w = lum > 0.0f ? knee * knee / (knee + 0.25f) / lum : 0.0f;
			const size_t o = static_cast<size_t>(by) * bw + bx;
			m_bloomA.r[o] = r * w; m_bloomA.g[o] = g * w; m_bloomA.b[o] = b * w;
		}
	});

	// separable blur two rounds
	for (int round = 0; round < 2; ++round)
	{
		m_jobs.ParallelFor(static_cast<uint32_t>(bh), [&](uint32_t y, uint32_t)
		{
			const size_t row = static_cast<size_t>(y) * bw;
			for (int x = 0; x < bw; ++x)
			{
				float r = m_bloomA.r[row + x] * kBloomWeights[0];
				float g = m_bloomA.g[row + x] * kBloomWeights[0];
				float b = m_bloomA.b[row + x] * kBloomWeights[0];
				for (int k = 1; k < 5; ++k)
				{
					const size_t l = row + std::max(x - k, 0), rr = row + std::min(x + k, bw - 1);
					r += (m_bloomA.r[l] + m_bloomA.r[rr]) * kBloomWeights[k];
					g += (m_bloomA.g[l] + m_bloomA.g[rr]) * kBloomWeights[k];
					b += (m_bloomA.b[l] + m_bloomA.b[rr]) * kBloomWeights[k];
				}
				m_bloomB.r[row + x] = r; m_bloomB.g[row + x] = g; m_bloomB.b[row + x] = b;
			}
		});
		m_jobs.ParallelFor(static_cast<uint32_t>(bh), [&](uint32_t y, uint32_t)
		{
			for (int x = 0; x < bw; ++x)
			{
				const size_t o = static_cast<size_t>(y) * bw + x;
				float r = m_bloomB.r[o] * kBloomWeights[0];
				float g = m_bloomB.g[o] * kBloomWeights[0];
				float b = m_bloomB.b[o] * kBloomWeights[0];
				for (int k = 1; k < 5; ++k)
				{
					const size_t u = static_cast<size_t>(std::max(static_cast<int>(y) - k, 0)) * bw + x;
					const size_t d = static_cast<size_t>(std::min(static_cast<int>(y) + k, bh - 1)) * bw + x;
					r += (m_bloomB.r[u] + m_bloomB.r[d]) * kBloomWeights[k];
					g += (m_bloomB.g[u] + m_bloomB.g[d]) * kBloomWeights[k];
					b += (m_bloomB.b[u] + m_bloomB.b[d]) * kBloomWeights[k];
				}
				m_bloomA.r[o] = r; m_bloomA.g[o] = g; m_bloomA.b[o] = b;
			}
		});
	}
}

// pass 6 composite

void pixel_engine::PESoftRenderer::CompositePass()
{
	const PEPostSettings& post = m_pList->post;

	// cache vignette per strength
	if (m_fVignetteBuilt != post.vignette)
	{
		m_fVignetteBuilt = post.vignette;
		const float cx = m_nWidth * 0.5f, cy = m_nHeight * 0.5f;
		const float maxD = std::sqrt(cx * cx + cy * cy);
		for (int y = 0; y < m_nHeight; ++y)
			for (int x = 0; x < m_nWidth; ++x)
			{
				const float dx = (x + 0.5f - cx) / maxD, dy = (y + 0.5f - cy) / maxD;
				const float d = std::sqrt(dx * dx + dy * dy);
				m_vignette[static_cast<size_t>(y) * m_nWidth + x] = 1.0f - post.vignette * d * d * 1.4f;
			}
	}

	simd::ToneParams tp{};
	tp.exposure   = post.exposure;
	tp.contrast   = post.contrast;
	tp.saturation = post.saturation;
	tp.liftR = post.lift.r; tp.liftG = post.lift.g; tp.liftB = post.lift.b;
	tp.gainR = post.gain.r; tp.gainG = post.gain.g; tp.gainB = post.gain.b;
	tp.dither = post.dither;
	tp.levels = post.dither ? static_cast<float>(std::max(post.ditherLevels, 2) - 1) : 255.0f;

	const bool bloom = post.bloomIntensity > 0.0f;
	const float bloomK = post.bloomIntensity;
	const int bw = m_nBloomW, bh = m_nBloomH;

	ForEachTile([&](const ScreenRect& tile, uint32_t)
	{
		alignas(32) float r[kTileW], g[kTileW], b[kTileW];
		const int w = tile.x1 - tile.x0;
		for (int y = tile.y0; y < tile.y1; ++y)
		{
			const size_t row = static_cast<size_t>(y) * m_nWidth + tile.x0;
			std::copy_n(m_hdr.r.data() + row, w, r);
			std::copy_n(m_hdr.g.data() + row, w, g);
			std::copy_n(m_hdr.b.data() + row, w, b);

			if (bloom)
			{
				// bilinear upsample
				const float fy = std::clamp((y + 0.5f) / 4.0f - 0.5f, 0.0f, static_cast<float>(bh - 1));
				const int y0 = static_cast<int>(fy), y1 = std::min(y0 + 1, bh - 1);
				const float ty = fy - y0;
				for (int i = 0; i < w; ++i)
				{
					const float fx = std::clamp((tile.x0 + i + 0.5f) / 4.0f - 0.5f, 0.0f, static_cast<float>(bw - 1));
					const int x0 = static_cast<int>(fx), x1 = std::min(x0 + 1, bw - 1);
					const float tx = fx - x0;
					const size_t a = static_cast<size_t>(y0) * bw + x0, bb = static_cast<size_t>(y0) * bw + x1;
					const size_t c = static_cast<size_t>(y1) * bw + x0, d = static_cast<size_t>(y1) * bw + x1;
					auto lerp2 = [&](const std::vector<float>& p)
					{
						const float top = p[a] + (p[bb] - p[a]) * tx;
						const float bot = p[c] + (p[d] - p[c]) * tx;
						return top + (bot - top) * ty;
					};
					r[i] += lerp2(m_bloomA.r) * bloomK;
					g[i] += lerp2(m_bloomA.g) * bloomK;
					b[i] += lerp2(m_bloomA.b) * bloomK;
				}
			}

			simd::Tonemap(r, g, b, m_vignette.data() + row, m_ldr.data() + row, w, tile.x0, y, tp);
		}
	});
}

// pass 7 ui

void pixel_engine::PESoftRenderer::DrawRect(const PERectCmd& r, const ScreenRect& clip)
{
	const int x0 = std::max(static_cast<int>(std::round(r.x)), clip.x0);
	const int y0 = std::max(static_cast<int>(std::round(r.y)), clip.y0);
	const int x1 = std::min(static_cast<int>(std::round(r.x + r.w)), clip.x1);
	const int y1 = std::min(static_cast<int>(std::round(r.y + r.h)), clip.y1);
	for (int y = y0; y < y1; ++y)
	{
		PEPixel* row = m_ldr.data() + static_cast<size_t>(y) * m_nWidth;
		for (int x = x0; x < x1; ++x) row[x] = Over(row[x], r.color);
	}
}

void pixel_engine::PESoftRenderer::UIPass()
{
	const auto& sprites = m_pList->uiSprites;
	const auto& rects   = m_pList->uiRects;
	if (sprites.empty() && rects.empty()) return;

	// merge rects sprites by layer
	std::vector<ScreenRect> spriteRects(sprites.size());
	for (size_t i = 0; i < sprites.size(); ++i)
	{
		const PESpriteCmd& s = sprites[i];
		const bool valid = s.image && s.srcW > 0 && s.srcH > 0 && s.srcX >= 0 && s.srcY >= 0 &&
			s.srcX + s.srcW <= s.image->Width() && s.srcY + s.srcH <= s.image->Height() && s.scale > 0.0f;
		spriteRects[i] = valid ? SpriteRect(s, 0.0f, 0.0f) : ScreenRect{ 0, 0, 0, 0 };
	}

	// stable sort by layer
	std::vector<uint32_t> rectOrder(rects.size()), spriteOrder(sprites.size());
	for (uint32_t i = 0; i < rectOrder.size(); ++i) rectOrder[i] = i;
	for (uint32_t i = 0; i < spriteOrder.size(); ++i) spriteOrder[i] = i;
	std::stable_sort(rectOrder.begin(), rectOrder.end(), [&](uint32_t a, uint32_t b) { return rects[a].layer < rects[b].layer; });
	std::stable_sort(spriteOrder.begin(), spriteOrder.end(), [&](uint32_t a, uint32_t b) { return sprites[a].layer < sprites[b].layer; });

	ForEachTile([&](const ScreenRect& tile, uint32_t)
	{
		size_t ri = 0, si = 0;
		while (ri < rectOrder.size() || si < spriteOrder.size())
		{
			const bool takeRect = si >= spriteOrder.size() ||
				(ri < rectOrder.size() && rects[rectOrder[ri]].layer <= sprites[spriteOrder[si]].layer);
			if (takeRect) DrawRect(rects[rectOrder[ri++]], tile);
			else
			{
				const uint32_t idx = spriteOrder[si++];
				const ScreenRect& sr = spriteRects[idx];
				if (sr.x1 > tile.x0 && sr.x0 < tile.x1 && sr.y1 > tile.y0 && sr.y0 < tile.y1)
					DrawSprite(sprites[idx], sr, tile, Target::UI);
			}
		}
	});
}

// pass 8 crt

void pixel_engine::PESoftRenderer::CrtPass()
{
	const int ow = m_nWidth * kCrtScale, oh = m_nHeight * kCrtScale;
	m_crt.resize(static_cast<size_t>(ow) * oh);

	// scanline and grille weights
	constexpr uint32_t scan[kCrtScale] = { 300, 280, 150 };
	constexpr uint32_t mask[kCrtScale][3] = { { 256, 210, 210 }, { 210, 256, 210 }, { 210, 210, 256 } };

	m_jobs.ParallelFor(static_cast<uint32_t>(oh), [&](uint32_t oy, uint32_t)
	{
		const PEPixel* src = m_ldr.data() + static_cast<size_t>(oy / kCrtScale) * m_nWidth;
		PEPixel* dst = m_crt.data() + static_cast<size_t>(oy) * ow;
		const uint32_t s = scan[oy % kCrtScale];
		for (int ox = 0; ox < ow; ++ox)
		{
			const PEPixel p = src[ox / kCrtScale];
			const uint32_t* m = mask[ox % kCrtScale];
			dst[ox] = PackRGBA(
				std::min(255u, (PixelR(p) * s >> 8) * m[0] >> 8),
				std::min(255u, (PixelG(p) * s >> 8) * m[1] >> 8),
				std::min(255u, (PixelB(p) * s >> 8) * m[2] >> 8),
				255u);
		}
	});
}
