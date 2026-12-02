// pixelfox by niffoxic mit
#pragma once

#include <cstdint>

#include "image.h"

namespace pixel_engine::simd
{
	struct ToneParams
	{
		float exposure{ 1.0f };
		float contrast{ 1.0f };
		float saturation{ 1.0f };
		float liftR{ 0.0f }, liftG{ 0.0f }, liftB{ 0.0f };
		float gainR{ 1.0f }, gainG{ 1.0f }, gainB{ 1.0f };
		float levels{ 255.0f };          // steps per channel minus one
		bool  dither{ false };
	};

	// avx2 path active
	bool IsAVX2Active() noexcept;
	bool IsAVX2Supported() noexcept;
	// toggle avx2 path
	void SetAVX2Enabled(bool enabled) noexcept;

	// premultiplied over blend
	void BlendOver(PEPixel* dst, const PEPixel* src, int count) noexcept;

	// fill pixels with value
	void Fill(PEPixel* dst, PEPixel value, int count) noexcept;

	// hdr to 8bit pixels
	void Tonemap(const float* r, const float* g, const float* b, const float* vignette,
		PEPixel* out, int count, int x, int y, const ToneParams& params) noexcept;

	namespace detail
	{
		void BlendOverScalar(PEPixel* dst, const PEPixel* src, int count) noexcept;
		void TonemapScalar(const float* r, const float* g, const float* b, const float* vignette,
			PEPixel* out, int count, int x, int y, const ToneParams& params) noexcept;
		void BlendOverAVX2(PEPixel* dst, const PEPixel* src, int count) noexcept;
		void TonemapAVX2(const float* r, const float* g, const float* b, const float* vignette,
			PEPixel* out, int count, int x, int y, const ToneParams& params) noexcept;
	}
} // namespace pixel engine simd
