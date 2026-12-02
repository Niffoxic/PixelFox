// pixelfox by niffoxic mit
#include "pch.h"
#include "simd.h"

#include <algorithm>
#include <atomic>
#include <cmath>

namespace
{
	const bool g_bAVX2Supported = IsProcessorFeaturePresent(PF_AVX2_INSTRUCTIONS_AVAILABLE) != FALSE;
	std::atomic<bool> g_bAVX2Enabled{ true };

	// 4x4 bayer matrix
	constexpr float kBayer[4][4] =
	{
		{  0.5f / 16, 8.5f / 16,  2.5f / 16, 10.5f / 16 },
		{ 12.5f / 16, 4.5f / 16, 14.5f / 16,  6.5f / 16 },
		{  3.5f / 16, 11.5f / 16, 1.5f / 16,  9.5f / 16 },
		{ 15.5f / 16, 7.5f / 16, 13.5f / 16,  5.5f / 16 },
	};

	inline uint32_t Div255(uint32_t v) noexcept { return (v + 128u + ((v + 128u) >> 8)) >> 8; }

	inline float Aces(float x) noexcept
	{
		return std::clamp((x * (2.51f * x + 0.03f)) / (x * (2.43f * x + 0.59f) + 0.14f), 0.0f, 1.0f);
	}
}

bool pixel_engine::simd::IsAVX2Supported() noexcept { return g_bAVX2Supported; }
bool pixel_engine::simd::IsAVX2Active() noexcept { return g_bAVX2Supported && g_bAVX2Enabled.load(std::memory_order_relaxed); }
void pixel_engine::simd::SetAVX2Enabled(bool enabled) noexcept { g_bAVX2Enabled.store(enabled, std::memory_order_relaxed); }

void pixel_engine::simd::BlendOver(PEPixel* dst, const PEPixel* src, int count) noexcept
{
	if (IsAVX2Active()) detail::BlendOverAVX2(dst, src, count);
	else                detail::BlendOverScalar(dst, src, count);
}

void pixel_engine::simd::detail::BlendOverScalar(PEPixel* dst, const PEPixel* src, int count) noexcept
{
	for (int i = 0; i < count; ++i)
	{
		const PEPixel s = src[i];
		const uint32_t a = PixelA(s);
		if (a == 0u) continue;
		if (a == 255u) { dst[i] = s; continue; }

		const PEPixel d = dst[i];
		const uint32_t ia = 255u - a;
		dst[i] = PackRGBA(
			PixelR(s) + Div255(PixelR(d) * ia),
			PixelG(s) + Div255(PixelG(d) * ia),
			PixelB(s) + Div255(PixelB(d) * ia),
			a + Div255(PixelA(d) * ia));
	}
}

void pixel_engine::simd::Fill(PEPixel* dst, PEPixel value, int count) noexcept
{
	std::fill_n(dst, count, value);
}

void pixel_engine::simd::Tonemap(const float* r, const float* g, const float* b, const float* vignette,
	PEPixel* out, int count, int x, int y, const ToneParams& p) noexcept
{
	if (IsAVX2Active()) detail::TonemapAVX2(r, g, b, vignette, out, count, x, y, p);
	else                detail::TonemapScalar(r, g, b, vignette, out, count, x, y, p);
}

void pixel_engine::simd::detail::TonemapScalar(const float* r, const float* g, const float* b, const float* vignette,
	PEPixel* out, int count, int x, int y, const ToneParams& p) noexcept
{
	const float* bayerRow = kBayer[y & 3];
	for (int i = 0; i < count; ++i)
	{
		const float v = p.exposure * vignette[i];
		float c[3] = { Aces(r[i] * v), Aces(g[i] * v), Aces(b[i] * v) };

		const float lift[3] = { p.liftR, p.liftG, p.liftB };
		const float gain[3] = { p.gainR, p.gainG, p.gainB };
		for (int k = 0; k < 3; ++k)
		{
			c[k] = c[k] * gain[k] + lift[k] * (1.0f - c[k]);
			c[k] = (c[k] - 0.5f) * p.contrast + 0.5f;
		}

		const float luma = 0.2126f * c[0] + 0.7152f * c[1] + 0.0722f * c[2];
		const float d = p.dither ? bayerRow[(x + i) & 3] : 0.5f;
		uint32_t q[3];
		for (int k = 0; k < 3; ++k)
		{
			float s = std::clamp(luma + (c[k] - luma) * p.saturation, 0.0f, 1.0f);
			s = std::floor(s * p.levels + d) / p.levels;
			q[k] = static_cast<uint32_t>(s * 255.0f + 0.5f);
		}
		out[i] = PackRGBA(q[0], q[1], q[2], 255u);
	}
}
