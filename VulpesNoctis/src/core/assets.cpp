// vulpes noctis mit license
#include "assets.h"

#include <algorithm>
#include <cmath>

#include <format>
#include <fstream>

#include <nlohmann/json.hpp>

#include "pixel_engine/utilities/logger/logger.h"

using namespace pixel_engine;

namespace
{
	uint32_t Hash(uint32_t x)
	{
		x ^= x >> 16; x *= 0x7feb352dU;
		x ^= x >> 15; x *= 0x846ca68bU;
		x ^= x >> 16;
		return x;
	}

	float Rand01(uint32_t a, uint32_t b, uint32_t seed)
	{
		return static_cast<float>(Hash(a * 73856093u ^ b * 19349663u ^ seed * 83492791u) & 0xFFFF) / 65535.0f;
	}

	PEPixel Rgb(uint32_t hex, uint32_t a = 255)
	{
		const uint32_t r = (hex >> 16) & 0xFF, g = (hex >> 8) & 0xFF, b = hex & 0xFF;
		// premultiply alpha
		return PackRGBA(r * a / 255, g * a / 255, b * a / 255, a);
	}

}

vn::Assets::Assets(std::filesystem::path root)
	: m_root(std::move(root))
{
}

const PEImage* vn::Assets::Image(const std::string& relativePath, bool normals)
{
	if (auto it = m_images.find(relativePath); it != m_images.end()) return it->second.get();
	auto img = PEImage::LoadPNG((m_root / relativePath).string());
	if (!img) return nullptr;
	if (normals) img->GenerateNormals();
	return Adopt(relativePath, std::move(img));
}

const PEImage* vn::Assets::Adopt(const std::string& key, std::unique_ptr<PEImage> image)
{
	auto& slot = m_images[key];
	if (slot) m_retired.push_back(std::move(slot)); // keep retired images alive
	slot = std::move(image);
	return slot.get();
}

const PEImage* vn::Assets::Find(const std::string& key) const
{
	const auto it = m_images.find(key);
	return it == m_images.end() ? nullptr : it->second.get();
}

std::unordered_map<std::string, vn::Clip> vn::Assets::LoadSheet(const std::string& relativeBase, bool loop)
{
	std::unordered_map<std::string, Clip> clips;
	std::ifstream in(m_root / (relativeBase + ".json"));
	if (!in) return clips;

	nlohmann::json meta;
	try { in >> meta; }
	catch (const std::exception& ex)
	{
		logger::error("Assets: bad sheet json '{}': {}", relativeBase, ex.what());
		return clips;
	}

	const PEImage* image = Find(relativeBase);
	if (!image)
	{
		auto img = PEImage::LoadPNG((m_root / (relativeBase + ".png")).string());
		if (!img) return clips;
		if (!img->LoadNormalMap((m_root / (relativeBase + "_n.png")).string())) img->GenerateNormals();
		image = Adopt(relativeBase, std::move(img));
	}

	const int fw = meta.value("frame_w", 0), fh = meta.value("frame_h", 0);
	const float px = meta.contains("pivot") ? meta["pivot"].value("x", fw * 0.5f) : fw * 0.5f;
	const float py = meta.contains("pivot") ? meta["pivot"].value("y", fh - 1.0f) : fh - 1.0f;
	if (fw <= 0 || fh <= 0) return clips;

	if (meta.contains("animations"))
	{
		for (const auto& [name, a] : meta["animations"].items())
		{
			Clip c{};
			c.image   = image;
			c.frameW  = fw; c.frameH = fh;
			const bool vertical = a.value("vertical", false);
			c.originX = (a.value("col", 0) + a.value("from", 0)) * fw;
			c.originY = a.value("row", 0) * fh;
			c.stepX   = vertical ? 0 : fw;
			c.stepY   = vertical ? fh : 0;
			c.frames  = a.value("count", 1);
			c.fps     = a.value("fps", 8.0f);
			c.loop    = loop;
			c.pivotX  = px; c.pivotY = py;
			clips[name] = c;
		}
	}
	else
	{
		// single sprite
		Clip c{};
		c.image = image; c.frameW = fw; c.frameH = fh; c.frames = 1; c.pivotX = px; c.pivotY = py;
		clips["default"] = c;
	}
	return clips;
}

const PEImage* vn::Assets::Crop(const std::string& sheet, int x, int y, int w, int h)
{
	const std::string key = std::format("{}#{},{},{},{}", sheet, x, y, w, h);
	if (const PEImage* found = Find(key)) return found;
	const PEImage* src = Image(sheet, false);
	if (!src || x < 0 || y < 0 || x + w > src->Width() || y + h > src->Height()) return nullptr;
	auto img = std::make_unique<PEImage>(w, h);
	for (int r = 0; r < h; ++r) std::copy_n(src->Row(y + r) + x, w, img->Row(r));
	img->GenerateNormals(1.5f);
	return Adopt(key, std::move(img));
}

// procedural art

std::unique_ptr<PEImage> vn::procedural::MakeSoftCircle(int size, PEPixel color)
{
	auto img = std::make_unique<PEImage>(size, size);
	const float c = (size - 1) * 0.5f;
	for (int y = 0; y < size; ++y)
		for (int x = 0; x < size; ++x)
		{
			const float d = std::sqrt((x - c) * (x - c) + (y - c) * (y - c)) / (size * 0.5f);
			const float a = std::clamp(1.0f - d, 0.0f, 1.0f);
			// quantise falloff steps
			const float q = std::floor(a * a * 4.0f) / 4.0f;
			const uint32_t A = static_cast<uint32_t>(q * PixelA(color));
			img->Row(y)[x] = PackRGBA(PixelR(color) * A / 255, PixelG(color) * A / 255, PixelB(color) * A / 255, A);
		}
	return img;
}

std::unique_ptr<PEImage> vn::procedural::MakeSlashArc(int size)
{
	// crescent pointing right
	auto img = std::make_unique<PEImage>(size, size);
	const float c = size * 0.5f;
	for (int y = 0; y < size; ++y)
		for (int x = 0; x < size; ++x)
		{
			const float dx = x + 0.5f - c * 0.6f, dy = y + 0.5f - c;
			const float r = std::sqrt(dx * dx + dy * dy) / c;
			const float ang = std::atan2(dy, dx);
			if (std::fabs(ang) > 1.25f || r < 0.62f || r > 0.95f) continue;
			const float edge = 1.0f - std::fabs(ang) / 1.25f;
			const float core = 1.0f - std::fabs(r - 0.8f) / 0.18f;
			const float v = std::clamp(edge * core * 1.6f, 0.0f, 1.0f);
			if (v < 0.15f) continue;
			const uint32_t A = v > 0.6f ? 255u : (v > 0.35f ? 170u : 90u);
			const PEPixel col = v > 0.6f ? Rgb(0xfff4d6, A) : Rgb(0xc9b8ff, A);
			img->Row(y)[x] = col;
		}
	return img;
}

std::unique_ptr<PEImage> vn::procedural::MakeBolt(int size)
{
	auto img = std::make_unique<PEImage>(size, size);
	const float c = (size - 1) * 0.5f;
	for (int y = 0; y < size; ++y)
		for (int x = 0; x < size; ++x)
		{
			const float d = std::sqrt((x - c) * (x - c) + (y - c) * (y - c)) / (size * 0.5f);
			if (d > 1.0f) continue;
			img->Row(y)[x] = d < 0.35f ? Rgb(0xffffff) : (d < 0.7f ? Rgb(0xc58cff) : Rgb(0x6a3fd1, 200));
		}
	return img;
}

std::unique_ptr<PEImage> vn::procedural::MakePixel()
{
	return std::make_unique<PEImage>(1, 1, 0xFFFFFFFFu);
}

std::unique_ptr<PEImage> vn::procedural::MakeTorch()
{
	auto img = std::make_unique<PEImage>(8, 16);
	for (int y = 6; y < 16; ++y) for (int x = 3; x < 5; ++x) img->Row(y)[x] = Rgb(y < 8 ? 0x8a8a95 : 0x5b3d26); // sword handle
	const int flame[6][8] =
	{
		{0,0,0,1,0,0,0,0},{0,0,1,1,1,0,0,0},{0,0,1,2,1,1,0,0},{0,1,2,3,2,1,0,0},{0,1,2,3,3,2,1,0},{0,0,1,2,2,1,0,0},
	};
	const uint32_t cols[4] = { 0, 0xc2410c, 0xf59e0b, 0xfff3b0 };
	for (int y = 0; y < 6; ++y) for (int x = 0; x < 8; ++x) if (flame[y][x]) img->Row(y)[x] = Rgb(cols[flame[y][x]]);
	img->GenerateNormals();
	return img;
}

std::unique_ptr<PEImage> vn::procedural::MakeGateRune()
{
	// violet rune column
	auto img = std::make_unique<PEImage>(16, 32);
	for (int y = 0; y < 32; ++y)
		for (int x = 2; x < 14; ++x)
		{
			const float edge = 1.0f - std::fabs(x - 7.5f) / 6.0f;
			const float wave = 0.5f + 0.5f * std::sin(y * 0.7f + x * 0.4f);
			const uint32_t a = static_cast<uint32_t>(std::clamp(edge * (0.35f + 0.35f * wave), 0.0f, 1.0f) * 255.0f);
			img->Row(y)[x] = Rgb(edge > 0.8f ? 0xd8b4fe : 0x8a4fa3, a);
		}
	const int rune[7][5] = { {0,1,1,1,0},{1,0,1,0,1},{0,0,1,0,0},{0,1,1,1,0},{0,0,1,0,0},{1,0,1,0,1},{0,1,1,1,0} };
	for (int y = 0; y < 7; ++y) for (int x = 0; x < 5; ++x) if (rune[y][x]) img->Row(12 + y)[5 + x] = Rgb(0xf4f0e8);
	return img;
}

std::unique_ptr<PEImage> vn::procedural::MakeShrine()
{
	// stone pillar with rune
	auto img = std::make_unique<PEImage>(24, 32);
	for (int y = 4; y < 32; ++y)
		for (int x = 4; x < 20; ++x)
		{
			const bool edge = x == 4 || x == 19;
			const float n = Rand01(x, y, 99);
			img->Row(y)[x] = edge ? Rgb(0x23212a) : Rgb(n > 0.6f ? 0x5a5866 : 0x4a4856);
		}
	for (int x = 2; x < 22; ++x) { img->Row(4)[x] = Rgb(0x6b6978); img->Row(5)[x] = Rgb(0x3b3946); img->Row(30)[x] = Rgb(0x2b2933); img->Row(31)[x] = Rgb(0x1d1b22); }
	const int rune[9][6] = { {0,0,1,1,0,0},{0,1,0,0,1,0},{1,0,1,1,0,1},{1,0,1,1,0,1},{0,1,0,0,1,0},{0,0,1,1,0,0},{0,0,1,1,0,0},{0,1,0,0,1,0},{1,0,0,0,0,1} };
	for (int y = 0; y < 9; ++y) for (int x = 0; x < 6; ++x) if (rune[y][x]) img->Row(10 + y)[9 + x] = Rgb(0x7dd3fc);
	img->GenerateNormals();
	return img;
}
