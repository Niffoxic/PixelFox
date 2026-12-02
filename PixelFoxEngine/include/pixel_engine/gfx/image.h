// pixelfox by niffoxic mit
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace pixel_engine
{
	// packed rgba pixel
	using PEPixel = uint32_t;

	constexpr PEPixel PackRGBA(uint32_t r, uint32_t g, uint32_t b, uint32_t a = 255u) noexcept
	{
		return (r & 0xFFu) | ((g & 0xFFu) << 8) | ((b & 0xFFu) << 16) | ((a & 0xFFu) << 24);
	}
	constexpr uint32_t PixelR(PEPixel p) noexcept { return  p        & 0xFFu; }
	constexpr uint32_t PixelG(PEPixel p) noexcept { return (p >> 8)  & 0xFFu; }
	constexpr uint32_t PixelB(PEPixel p) noexcept { return (p >> 16) & 0xFFu; }
	constexpr uint32_t PixelA(PEPixel p) noexcept { return (p >> 24) & 0xFFu; }

	// cpu premultiplied image
	class PEImage
	{
	public:
		PEImage() = default;
		PEImage(int width, int height, PEPixel fill = 0u);

		int Width () const noexcept { return m_nWidth; }
		int Height() const noexcept { return m_nHeight; }

		PEPixel*       Data()       noexcept { return m_pixels.data(); }
		const PEPixel* Data() const noexcept { return m_pixels.data(); }
		PEPixel*       Row(int y)       noexcept { return m_pixels.data() + static_cast<size_t>(y) * m_nWidth; }
		const PEPixel* Row(int y) const noexcept { return m_pixels.data() + static_cast<size_t>(y) * m_nWidth; }

		bool           HasNormals() const noexcept { return !m_normals.empty(); }
		const PEPixel* NormalRow(int y) const noexcept { return m_normals.data() + static_cast<size_t>(y) * m_nWidth; }
		void           SetNormals(std::vector<PEPixel> normals) { m_normals = std::move(normals); }

		// generate normal map
		void GenerateNormals(float strength = 2.0f);

		// load tangent normal map
		bool LoadNormalMap(const std::string& path, bool flipGreen = true);

		static std::unique_ptr<PEImage> LoadPNG(const std::string& path);
		// save opaque png
		static bool SavePNG(const std::string& path, const PEPixel* pixels, int width, int height);

	private:
		int m_nWidth { 0 };
		int m_nHeight{ 0 };
		std::vector<PEPixel> m_pixels;
		std::vector<PEPixel> m_normals;
	};
} // namespace pixel engine
