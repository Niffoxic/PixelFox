// pixelfox by niffoxic mit
// avx2 path runtime checked
#include "pch.h"
#include "simd.h"

#include <immintrin.h>

namespace
{
	constexpr float kBayer[4][4] =
	{
		{  0.5f / 16, 8.5f / 16,  2.5f / 16, 10.5f / 16 },
		{ 12.5f / 16, 4.5f / 16, 14.5f / 16,  6.5f / 16 },
		{  3.5f / 16, 11.5f / 16, 1.5f / 16,  9.5f / 16 },
		{ 15.5f / 16, 7.5f / 16, 13.5f / 16,  5.5f / 16 },
	};

	// exact divide by 255
	inline __m256i Div255Epi16(__m256i x) noexcept
	{
		const __m256i t = _mm256_add_epi16(x, _mm256_set1_epi16(128));
		return _mm256_srli_epi16(_mm256_add_epi16(t, _mm256_srli_epi16(t, 8)), 8);
	}

	inline __m256 Aces(__m256 x) noexcept
	{
		const __m256 num = _mm256_mul_ps(x, _mm256_add_ps(_mm256_mul_ps(_mm256_set1_ps(2.51f), x), _mm256_set1_ps(0.03f)));
		const __m256 den = _mm256_add_ps(_mm256_mul_ps(x, _mm256_add_ps(_mm256_mul_ps(_mm256_set1_ps(2.43f), x), _mm256_set1_ps(0.59f))), _mm256_set1_ps(0.14f));
		return _mm256_min_ps(_mm256_max_ps(_mm256_div_ps(num, den), _mm256_setzero_ps()), _mm256_set1_ps(1.0f));
	}
}

void pixel_engine::simd::detail::BlendOverAVX2(PEPixel* dst, const PEPixel* src, int count) noexcept
{
	const __m256i alphaShuffle = _mm256_setr_epi8(
		3, 3, 3, 3, 7, 7, 7, 7, 11, 11, 11, 11, 15, 15, 15, 15,
		3, 3, 3, 3, 7, 7, 7, 7, 11, 11, 11, 11, 15, 15, 15, 15);
	const __m256i zero   = _mm256_setzero_si256();
	const __m256i ones   = _mm256_set1_epi8(static_cast<char>(0xFF));
	const __m256i aMask  = _mm256_set1_epi32(static_cast<int>(0xFF000000u));

	int i = 0;
	for (; i + 8 <= count; i += 8)
	{
		const __m256i s = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(src + i));
		const __m256i a = _mm256_and_si256(s, aMask);

		// skip clear copy opaque
		if (_mm256_testz_si256(a, a)) continue;
		if (_mm256_testc_si256(a, aMask))
		{
			_mm256_storeu_si256(reinterpret_cast<__m256i*>(dst + i), s);
			continue;
		}

		const __m256i d  = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(dst + i));
		const __m256i ia = _mm256_xor_si256(_mm256_shuffle_epi8(s, alphaShuffle), ones); // inverse alpha per byte

		const __m256i lo = Div255Epi16(_mm256_mullo_epi16(_mm256_unpacklo_epi8(d, zero), _mm256_unpacklo_epi8(ia, zero)));
		const __m256i hi = Div255Epi16(_mm256_mullo_epi16(_mm256_unpackhi_epi8(d, zero), _mm256_unpackhi_epi8(ia, zero)));

		const __m256i r = _mm256_adds_epu8(s, _mm256_packus_epi16(lo, hi));
		_mm256_storeu_si256(reinterpret_cast<__m256i*>(dst + i), r);
	}

	if (i < count) BlendOverScalar(dst + i, src + i, count - i);
}

void pixel_engine::simd::detail::TonemapAVX2(const float* r, const float* g, const float* b, const float* vignette,
	PEPixel* out, int count, int x, int y, const ToneParams& p) noexcept
{
	const float* bayerRow = kBayer[y & 3];

	const __m256 one       = _mm256_set1_ps(1.0f);
	const __m256 zero      = _mm256_setzero_ps();
	const __m256 half      = _mm256_set1_ps(0.5f);
	const __m256 exposure  = _mm256_set1_ps(p.exposure);
	const __m256 contrast  = _mm256_set1_ps(p.contrast);
	const __m256 sat       = _mm256_set1_ps(p.saturation);
	const __m256 levels    = _mm256_set1_ps(p.levels);
	const __m256 invLevels = _mm256_set1_ps(255.0f / p.levels);
	const __m256 liftR = _mm256_set1_ps(p.liftR), liftG = _mm256_set1_ps(p.liftG), liftB = _mm256_set1_ps(p.liftB);
	const __m256 gainR = _mm256_set1_ps(p.gainR), gainG = _mm256_set1_ps(p.gainG), gainB = _mm256_set1_ps(p.gainB);
	const __m256 lumR  = _mm256_set1_ps(0.2126f), lumG = _mm256_set1_ps(0.7152f), lumB = _mm256_set1_ps(0.0722f);
	const __m256i alpha = _mm256_set1_epi32(static_cast<int>(0xFF000000u));

	auto grade = [&](__m256 c, __m256 lift, __m256 gain)
	{
		c = _mm256_add_ps(_mm256_mul_ps(c, gain), _mm256_mul_ps(lift, _mm256_sub_ps(one, c)));
		return _mm256_add_ps(_mm256_mul_ps(_mm256_sub_ps(c, half), contrast), half);
	};

	int i = 0;
	for (; i + 8 <= count; i += 8)
	{
		const __m256 v = _mm256_mul_ps(exposure, _mm256_loadu_ps(vignette + i));
		__m256 cr = grade(Aces(_mm256_mul_ps(_mm256_loadu_ps(r + i), v)), liftR, gainR);
		__m256 cg = grade(Aces(_mm256_mul_ps(_mm256_loadu_ps(g + i), v)), liftG, gainG);
		__m256 cb = grade(Aces(_mm256_mul_ps(_mm256_loadu_ps(b + i), v)), liftB, gainB);

		const __m256 luma = _mm256_add_ps(_mm256_add_ps(_mm256_mul_ps(cr, lumR), _mm256_mul_ps(cg, lumG)), _mm256_mul_ps(cb, lumB));
		cr = _mm256_min_ps(_mm256_max_ps(_mm256_add_ps(luma, _mm256_mul_ps(_mm256_sub_ps(cr, luma), sat)), zero), one);
		cg = _mm256_min_ps(_mm256_max_ps(_mm256_add_ps(luma, _mm256_mul_ps(_mm256_sub_ps(cg, luma), sat)), zero), one);
		cb = _mm256_min_ps(_mm256_max_ps(_mm256_add_ps(luma, _mm256_mul_ps(_mm256_sub_ps(cb, luma), sat)), zero), one);

		const int bx = (x + i) & 3;
		const __m256 d = p.dither
			? _mm256_setr_ps(bayerRow[bx], bayerRow[(bx + 1) & 3], bayerRow[(bx + 2) & 3], bayerRow[(bx + 3) & 3],
			                 bayerRow[bx], bayerRow[(bx + 1) & 3], bayerRow[(bx + 2) & 3], bayerRow[(bx + 3) & 3])
			: half;

		auto quant = [&](__m256 c)
		{
			const __m256 q = _mm256_floor_ps(_mm256_add_ps(_mm256_mul_ps(c, levels), d));
			return _mm256_cvttps_epi32(_mm256_add_ps(_mm256_mul_ps(q, invLevels), half));
		};

		const __m256i ir = quant(cr), ig = quant(cg), ib = quant(cb);
		const __m256i px = _mm256_or_si256(_mm256_or_si256(ir, _mm256_slli_epi32(ig, 8)),
			_mm256_or_si256(_mm256_slli_epi32(ib, 16), alpha));
		_mm256_storeu_si256(reinterpret_cast<__m256i*>(out + i), px);
	}

	if (i < count) TonemapScalar(r + i, g + i, b + i, vignette + i, out + i, count - i, x + i, y, p);
}
