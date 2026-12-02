// vulpes noctis mit license
#include "flow_field.h"

#include <cmath>

#include "tilemap.h"

void vn::FlowField::Build(const TileMap& map, float targetX, float targetY, int radiusCells)
{
	m_nSize = radiusCells * 2 + 1;
	const int tx = static_cast<int>(std::floor(targetX / kCell));
	const int ty = static_cast<int>(std::floor(targetY / kCell));
	m_nOriginX = tx - radiusCells;
	m_nOriginY = ty - radiusCells;
	m_dist.assign(static_cast<size_t>(m_nSize) * m_nSize, kUnreached);
	m_queue.clear();

	auto walkable = [&](int cx, int cy)
	{
		return !map.SolidAt(cx * kCell + kCell * 0.5f, cy * kCell + kCell * 0.5f);
	};

	m_dist[Index(tx, ty)] = 0;
	m_queue.push_back(Index(tx, ty));

	// four neighbour bfs
	constexpr int dx[4] = { 1, -1, 0, 0 };
	constexpr int dy[4] = { 0, 0, 1, -1 };
	for (size_t head = 0; head < m_queue.size(); ++head)
	{
		const int idx = m_queue[head];
		const int cx = m_nOriginX + idx % m_nSize, cy = m_nOriginY + idx / m_nSize;
		const uint16_t d = m_dist[idx];
		for (int k = 0; k < 4; ++k)
		{
			const int nx = cx + dx[k], ny = cy + dy[k];
			if (!Inside(nx, ny)) continue;
			const int ni = Index(nx, ny);
			if (m_dist[ni] != kUnreached || !walkable(nx, ny)) continue;
			m_dist[ni] = static_cast<uint16_t>(d + 1);
			m_queue.push_back(ni);
		}
	}
}

uint16_t vn::FlowField::Distance(float x, float y) const
{
	const int cx = static_cast<int>(std::floor(x / kCell)), cy = static_cast<int>(std::floor(y / kCell));
	return Inside(cx, cy) ? m_dist[Index(cx, cy)] : kUnreached;
}

bool vn::FlowField::Direction(float x, float y, float& outX, float& outY) const
{
	const int cx = static_cast<int>(std::floor(x / kCell)), cy = static_cast<int>(std::floor(y / kCell));
	if (!Inside(cx, cy)) return false;
	uint16_t best = m_dist[Index(cx, cy)];
	if (best == kUnreached || best == 0) return false;

	// lowest open neighbour
	int bx = 0, by = 0;
	for (int oy = -1; oy <= 1; ++oy)
		for (int ox = -1; ox <= 1; ++ox)
		{
			if (!ox && !oy) continue;
			const int nx = cx + ox, ny = cy + oy;
			if (!Inside(nx, ny)) continue;
			if (ox && oy && (m_dist[Index(cx + ox, cy)] == kUnreached || m_dist[Index(cx, cy + oy)] == kUnreached)) continue;
			const uint16_t d = m_dist[Index(nx, ny)];
			if (d < best) { best = d; bx = ox; by = oy; }
		}
	if (!bx && !by) return false;

	// aim at cell centre
	const float targetX = (cx + bx + 0.5f) * kCell, targetY = (cy + by + 0.5f) * kCell;
	float ddx = targetX - x, ddy = targetY - y;
	const float len = std::sqrt(ddx * ddx + ddy * ddy);
	if (len < 1e-4f) return false;
	outX = ddx / len; outY = ddy / len;
	return true;
}
