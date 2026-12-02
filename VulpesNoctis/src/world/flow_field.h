// vulpes noctis mit license
#pragma once

#include <cstdint>
#include <vector>

namespace vn
{
	class TileMap;

	// shared bfs distance field
	class FlowField final
	{
	public:
		static constexpr int kCell = 8;
		static constexpr uint16_t kUnreached = 0xFFFF;

		void Build(const TileMap& map, float targetX, float targetY, int radiusCells = 48);

		// walk direction
		bool Direction(float x, float y, float& dx, float& dy) const;

		// path distance in cells
		uint16_t Distance(float x, float y) const;

	private:
		int Index(int cx, int cy) const { return (cy - m_nOriginY) * m_nSize + (cx - m_nOriginX); }
		bool Inside(int cx, int cy) const { return cx >= m_nOriginX && cy >= m_nOriginY && cx < m_nOriginX + m_nSize && cy < m_nOriginY + m_nSize; }

	private:
		int m_nOriginX{ 0 }, m_nOriginY{ 0 };
		int m_nSize{ 0 };
		std::vector<uint16_t> m_dist;
		std::vector<int>      m_queue;
	};
} // namespace vn
