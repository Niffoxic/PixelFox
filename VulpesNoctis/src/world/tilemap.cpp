// vulpes noctis mit license
#include "tilemap.h"

#include <algorithm>
#include <cmath>
#include <random>

using namespace pixel_engine;

namespace
{
	// tile level blockers
	bool BlocksLight(uint8_t tile) { return tile == vn::Tile_WallTop || tile == vn::Tile_WallFace; }
}

uint8_t vn::TileMap::Ground(int tx, int ty) const noexcept
{
	if (tx < 0 || ty < 0 || tx >= m_nW || ty >= m_nH) return Tile_WallTop;
	return m_ground[static_cast<size_t>(ty) * m_nW + tx];
}

bool vn::TileMap::SolidTile(int tx, int ty) const noexcept
{
	if (tx < 0 || ty < 0 || tx >= m_nW || ty >= m_nH) return true;
	return m_solid[static_cast<size_t>(ty) * m_nW + tx] != 0u;
}

bool vn::TileMap::SolidAt(float x, float y) const noexcept
{
	const int tx = static_cast<int>(std::floor(x / kTile)), ty = static_cast<int>(std::floor(y / kTile));
	if (SolidTile(tx, ty)) return true;
	const int fw = m_nW * 2;
	const int fx = static_cast<int>(std::floor(x / kShadowCell)), fy = static_cast<int>(std::floor(y / kShadowCell));
	if (fx < 0 || fy < 0 || fx >= fw || fy >= m_nH * 2) return true;
	return m_blockFine[static_cast<size_t>(fy) * fw + fx] != 0u;
}

bool vn::TileMap::BoxBlocked(float x0, float y0, float x1, float y1) const noexcept
{
	// sample every 8 px
	for (float y = y0; ; y = std::min(y + kShadowCell, y1))
	{
		for (float x = x0; ; x = std::min(x + kShadowCell, x1))
		{
			if (SolidAt(x, y)) return true;
			if (x >= x1) break;
		}
		if (y >= y1) break;
	}
	return false;
}

bool vn::TileMap::MoveBox(float& cx, float& cy, float hw, float hh, float dx, float dy) const noexcept
{
	bool blocked = false;
	constexpr float eps = 0.01f;

	// substep against tunnelling
	const int steps = std::max(1, static_cast<int>(std::ceil(std::max(std::fabs(dx), std::fabs(dy)) / 4.0f)));
	const float sx = dx / steps, sy = dy / steps;
	for (int i = 0; i < steps; ++i)
	{
		if (sx != 0.0f)
		{
			const float nx = cx + sx;
			if (BoxBlocked(nx - hw, cy - hh, nx + hw - eps, cy + hh - eps)) blocked = true;
			else cx = nx;
		}
		if (sy != 0.0f)
		{
			const float ny = cy + sy;
			if (BoxBlocked(cx - hw, ny - hh, cx + hw - eps, ny + hh - eps)) blocked = true;
			else cy = ny;
		}
	}
	return blocked;
}

bool vn::TileMap::LineOfSight(float ax, float ay, float bx, float by) const noexcept
{
	const float dx = bx - ax, dy = by - ay;
	const float len = std::sqrt(dx * dx + dy * dy);
	const int steps = static_cast<int>(len / 4.0f);
	const int fw = m_nW * 2;
	for (int i = 1; i < steps; ++i)
	{
		const float t = static_cast<float>(i) / steps;
		const int fx = static_cast<int>((ax + dx * t) / kShadowCell), fy = static_cast<int>((ay + dy * t) / kShadowCell);
		if (fx < 0 || fy < 0 || fx >= fw || fy >= m_nH * 2) return false;
		if (m_shadow[static_cast<size_t>(fy) * fw + fx]) return false;
	}
	return true;
}

PEShadowGrid vn::TileMap::ShadowGrid() const noexcept
{
	return { m_shadow.data(), m_nW * 2, m_nH * 2, kShadowCell, 0.0f, 0.0f };
}

void vn::TileMap::Set(int tx, int ty, uint8_t tile, bool solid)
{
	if (tx < 0 || ty < 0 || tx >= m_nW || ty >= m_nH) return;
	m_ground[static_cast<size_t>(ty) * m_nW + tx] = tile;
	m_solid [static_cast<size_t>(ty) * m_nW + tx] = solid ? 1u : 0u;
}

void vn::TileMap::BlockProp(float x, float y, float hw, float hh, bool blocksLight)
{
	const int fw = m_nW * 2;
	for (int fy = static_cast<int>((y - hh) / kShadowCell); fy <= static_cast<int>((y + hh - 1) / kShadowCell); ++fy)
		for (int fx = static_cast<int>((x - hw) / kShadowCell); fx <= static_cast<int>((x + hw - 1) / kShadowCell); ++fx)
			if (fx >= 0 && fy >= 0 && fx < fw && fy < m_nH * 2)
			{
				m_blockFine[static_cast<size_t>(fy) * fw + fx] = 1u;
				if (blocksLight) m_shadow[static_cast<size_t>(fy) * fw + fx] = 1u;
			}
}

void vn::TileMap::CarvePath(int x0, int y0, int x1, int y1, int width, uint32_t seed)
{
	std::mt19937 rng(seed);
	std::uniform_int_distribution<int> wobble(-1, 1);
	int x = x0, y = y0;
	int guard = 0;
	while ((x != x1 || y != y1) && guard++ < 4000)
	{
		for (int oy = -width / 2; oy <= width / 2; ++oy)
			for (int ox = -width / 2; ox <= width / 2; ++ox)
			{
				const int tx = x + ox, ty = y + oy;
				if (tx <= 0 || ty <= 0 || tx >= m_nW - 1 || ty >= m_nH - 1) continue;
				const uint8_t g = Ground(tx, ty);
				if (g == Tile_Water) Set(tx, ty, Tile_Bridge, false);
				else if (g != Tile_Stone0 && g != Tile_Stone1 && g != Tile_WallTop && g != Tile_WallFace) Set(tx, ty, Tile_Dirt, false);
			}
		// wobbly walk to target
		if (rng() % 3 == 0) { x += wobble(rng); y += wobble(rng); }
		else if (std::abs(x1 - x) > std::abs(y1 - y)) x += (x1 > x) ? 1 : -1;
		else y += (y1 > y) ? 1 : -1;
		x = std::clamp(x, 1, m_nW - 2);
		y = std::clamp(y, 1, m_nH - 2);
	}
}

void vn::TileMap::BuildRuin(int x, int y, int w, int h, uint32_t seed)
{
	std::mt19937 rng(seed);
	// stone floor
	for (int ty = y; ty < y + h; ++ty)
		for (int tx = x; tx < x + w; ++tx)
			Set(tx, ty, (rng() % 5 == 0) ? Tile_Stone1 : Tile_Stone0, false);

	// broken outer walls
	auto wall = [&](int tx, int ty)
	{
		Set(tx, ty, Tile_WallTop, true);
		if (ty + 1 < m_nH && Ground(tx, ty + 1) != Tile_WallTop) Set(tx, ty + 1, Tile_WallFace, true);
	};
	const int gapTop = x + 2 + static_cast<int>(rng() % std::max(1, w - 6));
	const int gapBottom = x + 2 + static_cast<int>(rng() % std::max(1, w - 6));
	for (int tx = x; tx < x + w; ++tx)
	{
		if (tx < gapTop || tx > gapTop + 2) wall(tx, y);
		if ((tx < gapBottom || tx > gapBottom + 2) && rng() % 7 != 0) wall(tx, y + h - 2);
	}
	for (int ty = y; ty < y + h - 1; ++ty)
	{
		if (rng() % 6 != 0) wall(x, ty);
		if (rng() % 6 != 0) wall(x + w - 1, ty);
	}
	// wall torches
	m_props.push_back({ PropKind::Torch, (x + 2) * static_cast<float>(kTile), (y + 2) * static_cast<float>(kTile), 0 });
	m_props.push_back({ PropKind::Torch, (x + w - 2) * static_cast<float>(kTile), (y + 2) * static_cast<float>(kTile), 0 });
}

void vn::TileMap::Generate(int width, int height, uint32_t seed)
{
	m_nW = width; m_nH = height;
	const size_t n = static_cast<size_t>(width) * height;
	m_ground.assign(n, Tile_Grass0);
	m_solid.assign(n, 0u);
	m_blockFine.assign(n * 4, 0u);
	m_shadow.assign(n * 4, 0u);
	m_props.clear();
	m_spawns.clear();

	std::mt19937 rng(seed);
	std::uniform_real_distribution<float> u01(0.0f, 1.0f);

	// grass variants
	for (size_t i = 0; i < n; ++i)
	{
		const float r = u01(rng);
		m_ground[i] = r < 0.06f ? Tile_Grass2 : (r < 0.5f ? Tile_Grass1 : Tile_Grass0);
	}

	// forest density automata
	std::vector<uint8_t> forest(n);
	for (size_t i = 0; i < n; ++i) forest[i] = u01(rng) < 0.47f ? 1u : 0u;
	for (int iter = 0; iter < 5; ++iter)
	{
		std::vector<uint8_t> next(n);
		for (int y = 0; y < height; ++y)
			for (int x = 0; x < width; ++x)
			{
				int count = 0;
				for (int oy = -1; oy <= 1; ++oy)
					for (int ox = -1; ox <= 1; ++ox)
					{
						const int nx = x + ox, ny = y + oy;
						count += (nx < 0 || ny < 0 || nx >= width || ny >= height) ? 1 : forest[static_cast<size_t>(ny) * width + nx];
					}
				next[static_cast<size_t>(y) * width + x] = count >= 5 ? 1u : 0u;
			}
		forest.swap(next);
	}

	// points of interest
	const int cx = width / 2, cy = height / 2;
	auto clearCircle = [&](int px, int py, int r)
	{
		for (int y = py - r; y <= py + r; ++y)
			for (int x = px - r; x <= px + r; ++x)
				if (x >= 0 && y >= 0 && x < width && y < height && (x - px) * (x - px) + (y - py) * (y - py) <= r * r)
					forest[static_cast<size_t>(y) * width + x] = 0u;
	};
	clearCircle(cx, cy, 9); // hub clearing
	const int rx = cx + 34, ry = cy - 22; // ruins north east
	const int px = cx - 30, py = cy + 18; // pond south west
	const int gx = cx - 28, gy = cy - 26; // corrupted grove north west
	const int bx = cx + 30, by = cy + 24; // boss arena south east
	clearCircle(rx + 8, ry + 6, 13);
	clearCircle(px, py, 11);
	clearCircle(gx, gy, 10);
	clearCircle(bx, by, 11);

	// pond water
	for (int y = py - 6; y <= py + 6; ++y)
		for (int x = px - 8; x <= px + 8; ++x)
		{
			const float d = std::sqrt(static_cast<float>((x - px) * (x - px)) / 64.0f + static_cast<float>((y - py) * (y - py)) / 36.0f);
			if (d + u01(rng) * 0.15f < 1.0f) Set(x, y, Tile_Water, true);
		}
	// corrupted ground
	for (int y = gy - 9; y <= gy + 9; ++y)
		for (int x = gx - 9; x <= gx + 9; ++x)
			if ((x - gx) * (x - gx) + (y - gy) * (y - gy) <= 70 + static_cast<int>(u01(rng) * 20)) Set(x, y, Tile_Corrupt, false);

	BuildRuin(rx, ry, 16, 12, seed + 3);
	// boss stone circle
	for (int y = by - 8; y <= by + 8; ++y)
		for (int x = bx - 8; x <= bx + 8; ++x)
			if ((x - bx) * (x - bx) + (y - by) * (y - by) <= 56) Set(x, y, (x + y) % 5 ? Tile_Stone0 : Tile_Stone1, false);

	// paths from hub
	auto carveForest = [&](int x0, int y0, int x1, int y1, uint32_t s)
	{
		CarvePath(x0, y0, x1, y1, 3, s);
		for (size_t i = 0; i < n; ++i)
			if (m_ground[i] == Tile_Dirt || m_ground[i] == Tile_Bridge) forest[i] = 0u;
	};
	carveForest(cx, cy, rx + 8, ry + 11, seed + 11);
	carveForest(cx, cy, px + 9, py, seed + 12);
	carveForest(cx, cy, gx, gy, seed + 13);
	carveForest(cx, cy, bx, by, seed + 14);

	// boss crater ring
	m_gate.clear();
	for (int y = by - 12; y <= by + 12; ++y)
		for (int x = bx - 12; x <= bx + 12; ++x)
		{
			const float d = std::sqrt(static_cast<float>((x - bx) * (x - bx) + (y - by) * (y - by)));
			if (d < 9.5f || d >= 11.0f || x <= 0 || y <= 0 || x >= width - 1 || y >= height - 1) continue;
			const uint8_t g = Ground(x, y);
			if (g == Tile_Dirt || g == Tile_Bridge) { Set(x, y, Tile_Stone1, false); m_gate.push_back({ x, y }); }
			else Set(x, y, Tile_WallTop, true);
		}
	m_fArenaX = bx * static_cast<float>(kTile) + 8; m_fArenaY = by * static_cast<float>(kTile) + 8;
	m_fArenaR = 9.0f * kTile;

	// hub stone ground
	for (int y = cy - 3; y <= cy + 3; ++y)
		for (int x = cx - 3; x <= cx + 3; ++x)
			if ((x - cx) * (x - cx) + (y - cy) * (y - cy) <= 10) Set(x, y, Tile_Stone0, false);

	// trees on forest
	for (int y = 2; y < height - 1; ++y)
		for (int x = 1; x < width - 1; ++x)
		{
			const size_t i = static_cast<size_t>(y) * width + x;
			if (m_solid[i] || m_ground[i] == Tile_Dirt || m_ground[i] == Tile_Bridge || m_ground[i] == Tile_Stone0 || m_ground[i] == Tile_Stone1) continue;
			const bool edge = x < 3 || y < 4 || x >= width - 3 || y >= height - 2;
			const float chance = edge ? 0.9f : (forest[i] ? 0.55f : 0.015f);
			if (u01(rng) < chance && (x + y) % 2 == 0)
			{
				const float wx = x * static_cast<float>(kTile) + kTile * 0.5f + (u01(rng) - 0.5f) * 6.0f;
				const float wy = y * static_cast<float>(kTile) + kTile * 0.5f;
				m_props.push_back({ PropKind::Tree, wx, wy, static_cast<uint8_t>(rng() % 3) });
				BlockProp(wx, wy - 2, 5, 4);
			}
			else if (u01(rng) < 0.01f)
			{
				const float wx = x * static_cast<float>(kTile) + 8, wy = y * static_cast<float>(kTile) + 10;
				m_props.push_back({ PropKind::Rock, wx, wy, static_cast<uint8_t>(rng() % 3) });
				BlockProp(wx, wy - 3, 5, 3);
			}
		}

	// solid map border
	for (int x = 0; x < width; ++x) { m_solid[x] = 1; m_solid[static_cast<size_t>(height - 1) * width + x] = 1; }
	for (int y = 0; y < height; ++y) { m_solid[static_cast<size_t>(y) * width] = 1; m_solid[static_cast<size_t>(y) * width + width - 1] = 1; }

	// shrine and torches
	m_props.push_back({ PropKind::Shrine, cx * static_cast<float>(kTile) + 8, cy * static_cast<float>(kTile) + 4, 0 });
	BlockProp(cx * static_cast<float>(kTile) + 8, cy * static_cast<float>(kTile) - 2, 8, 5);
	for (int i = 0; i < 4; ++i)
	{
		const float a = i * 1.5708f + 0.785f;
		m_props.push_back({ PropKind::Torch, cx * static_cast<float>(kTile) + 8 + std::cos(a) * 60.0f, cy * static_cast<float>(kTile) + std::sin(a) * 52.0f, 0 });
	}
	m_fElderX = cx * static_cast<float>(kTile) - 22; m_fElderY = cy * static_cast<float>(kTile) + 14;
	m_fMerchantX = (cx + 7) * static_cast<float>(kTile); m_fMerchantY = (cy + 3) * static_cast<float>(kTile);
	BlockProp(m_fMerchantX, m_fMerchantY - 3, 6, 3, false);
	m_fStartX = cx * static_cast<float>(kTile) + 8;
	m_fStartY = cy * static_cast<float>(kTile) + 40;

	// enemy spawns
	auto spawnRing = [&](SpawnKind k, int ax, int ay, int count, float radius)
	{
		for (int i = 0; i < count; ++i)
		{
			for (int tries = 0; tries < 20; ++tries)
			{
				const float a = u01(rng) * 6.2831f, r = radius * (0.3f + 0.7f * u01(rng));
				const float wx = ax * static_cast<float>(kTile) + std::cos(a) * r;
				const float wy = ay * static_cast<float>(kTile) + std::sin(a) * r;
				if (!BoxBlocked(wx - 6, wy - 6, wx + 6, wy + 6)) { m_spawns.push_back({ k, wx, wy }); break; }
			}
		}
	};
	spawnRing(SpawnKind::Goblin,   rx + 8, ry + 6, 7, 120.0f);
	spawnRing(SpawnKind::Skeleton, rx + 8, ry + 6, 4, 80.0f);
	spawnRing(SpawnKind::Mushroom, gx, gy, 6, 120.0f);
	spawnRing(SpawnKind::FireDog,  px + 2, py - 10, 4, 100.0f);
	spawnRing(SpawnKind::Goblin,   (cx + gx) / 2, (cy + gy) / 2, 3, 60.0f);
	// find free spot
	auto placeFree = [&](SpawnKind k, float x, float y, float half)
	{
		for (float r = 0.0f; r < 160.0f; r += 8.0f)
			for (int a = 0; a < 16; ++a)
			{
				const float tx = x + std::cos(a * 0.3927f) * r, ty = y + std::sin(a * 0.3927f) * r;
				if (!BoxBlocked(tx - half, ty - half, tx + half, ty)) { m_spawns.push_back({ k, tx, ty }); return; }
				if (r == 0.0f) break;
			}
	};
	placeFree(SpawnKind::Boss, bx * static_cast<float>(kTile), by * static_cast<float>(kTile), 14.0f);
	// shard guardians
	placeFree(SpawnKind::EliteSentinel, (rx + 8) * static_cast<float>(kTile), (ry + 6) * static_cast<float>(kTile), 10.0f);
	placeFree(SpawnKind::EliteRotcap,   gx * static_cast<float>(kTile), (gy - 2) * static_cast<float>(kTile), 10.0f);
	placeFree(SpawnKind::EliteHound,    (px + 10) * static_cast<float>(kTile), (py - 6) * static_cast<float>(kTile), 10.0f);

	BuildShadowGrid();
	m_bGateOpen = true;
	SetGateOpen(false);
}

void vn::TileMap::SetGateOpen(bool open)
{
	if (open == m_bGateOpen) return;
	m_bGateOpen = open;
	const int fw = m_nW * 2;
	for (const auto& [tx, ty] : m_gate)
		for (int k = 0; k < 4; ++k)
		{
			const size_t i = static_cast<size_t>(ty * 2 + k / 2) * fw + tx * 2 + k % 2;
			m_blockFine[i] = open ? 0u : 1u;
			m_shadow[i]    = open ? 0u : 1u;
		}
}

void vn::TileMap::BuildShadowGrid()
{
	const int fw = m_nW * 2;
	for (int ty = 0; ty < m_nH; ++ty)
		for (int tx = 0; tx < m_nW; ++tx)
		{
			if (!BlocksLight(Ground(tx, ty))) continue;
			for (int k = 0; k < 4; ++k)
				m_shadow[static_cast<size_t>(ty * 2 + k / 2) * fw + tx * 2 + k % 2] = 1u;
		}
}

void vn::TileMap::DrawGround(PEDrawList& list, const PEImage* atlas, float camX, float camY, int viewW, int viewH) const
{
	const int tx0 = std::max(0, static_cast<int>(std::floor(camX / kTile)));
	const int ty0 = std::max(0, static_cast<int>(std::floor(camY / kTile)));
	const int tx1 = std::min(m_nW - 1, static_cast<int>(std::floor((camX + viewW) / kTile)));
	const int ty1 = std::min(m_nH - 1, static_cast<int>(std::floor((camY + viewH) / kTile)));

	for (int ty = ty0; ty <= ty1; ++ty)
		for (int tx = tx0; tx <= tx1; ++tx)
		{
			const uint8_t t = Ground(tx, ty);
			PESpriteCmd s{};
			s.image = atlas;
			s.srcX = static_cast<int16_t>(t * kTile);
			s.srcW = kTile; s.srcH = kTile;
			s.x = static_cast<float>(tx * kTile);
			s.y = static_cast<float>(ty * kTile);
			s.layer = 0;
			s.sortY = static_cast<float>(ty);
			if (t == Tile_Water) s.emissive = 0.05f;
			list.worldSprites.push_back(s);
		}
}
