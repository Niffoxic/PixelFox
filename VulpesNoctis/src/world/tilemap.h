// vulpes noctis mit license
#pragma once

#include <cstdint>
#include <vector>

#include "pixel_engine/gfx/draw_list.h"

namespace vn
{
	enum TileId : uint8_t
	{
		Tile_Grass0, Tile_Grass1, Tile_Grass2, Tile_Dirt, Tile_Stone0, Tile_Stone1,
		Tile_WallTop, Tile_WallFace, Tile_Water, Tile_Corrupt, Tile_GrassDirt, Tile_Bridge,
		Tile_Count
	};

	enum class PropKind : uint8_t { Tree, Rock, Torch, Shrine };

	struct Prop
	{
		PropKind kind;
		float x, y; // prop feet position
		uint8_t variant;
	};

	enum class SpawnKind : uint8_t { Goblin, Skeleton, Mushroom, FireDog, Boss, EliteSentinel, EliteRotcap, EliteHound };

	struct SpawnPoint
	{
		SpawnKind kind;
		float x, y;
	};

	class TileMap final
	{
	public:
		static constexpr int kTile = 16;
		static constexpr int kShadowCell = 8;

		void Generate(int width, int height, uint32_t seed);

		int Width () const noexcept { return m_nW; }
		int Height() const noexcept { return m_nH; }
		float PixelWidth () const noexcept { return static_cast<float>(m_nW * kTile); }
		float PixelHeight() const noexcept { return static_cast<float>(m_nH * kTile); }

		uint8_t Ground(int tx, int ty) const noexcept;
		bool SolidTile(int tx, int ty) const noexcept;
		bool SolidAt(float x, float y) const noexcept;
		bool BoxBlocked(float x0, float y0, float x1, float y1) const noexcept;

		// slide box along walls
		bool MoveBox(float& cx, float& cy, float hw, float hh, float dx, float dy) const noexcept;

		// line of sight
		bool LineOfSight(float ax, float ay, float bx, float by) const noexcept;

		pixel_engine::PEShadowGrid ShadowGrid() const noexcept;

		const std::vector<Prop>&       Props()  const noexcept { return m_props; }
		const std::vector<SpawnPoint>& Spawns() const noexcept { return m_spawns; }
		// crater rune gate
		void SetGateOpen(bool open);
		bool GateOpen() const noexcept { return m_bGateOpen; }
		const std::vector<std::pair<int, int>>& GateTiles() const noexcept { return m_gate; }
		float ArenaX() const noexcept { return m_fArenaX; }
		float ArenaY() const noexcept { return m_fArenaY; }
		float ArenaRadius() const noexcept { return m_fArenaR; }

		// npc positions
		float ElderX() const noexcept { return m_fElderX; }
		float ElderY() const noexcept { return m_fElderY; }
		float MerchantX() const noexcept { return m_fMerchantX; }
		float MerchantY() const noexcept { return m_fMerchantY; }

		float StartX() const noexcept { return m_fStartX; }
		float StartY() const noexcept { return m_fStartY; }

		// emit ground tiles
		void DrawGround(pixel_engine::PEDrawList& list, const pixel_engine::PEImage* atlas, float camX, float camY, int viewW, int viewH) const;

	private:
		void Set(int tx, int ty, uint8_t tile, bool solid);
		void CarvePath(int x0, int y0, int x1, int y1, int width, uint32_t seed);
		void BuildRuin(int x, int y, int w, int h, uint32_t seed);
		void BuildShadowGrid();
		void BlockProp(float x, float y, float hw, float hh, bool blocksLight = true);

	private:
		int m_nW{ 0 }, m_nH{ 0 };
		std::vector<uint8_t> m_ground;
		std::vector<uint8_t> m_solid; // blocks movement
		std::vector<uint8_t> m_blockFine; // fine movement blockers
		std::vector<uint8_t> m_shadow; // blocks light
		std::vector<Prop>       m_props;
		std::vector<SpawnPoint> m_spawns;
		float m_fStartX{ 0 }, m_fStartY{ 0 };
		std::vector<std::pair<int, int>> m_gate;
		bool  m_bGateOpen{ false };
		float m_fArenaX{ 0 }, m_fArenaY{ 0 }, m_fArenaR{ 0 };
		float m_fElderX{ 0 }, m_fElderY{ 0 }, m_fMerchantX{ 0 }, m_fMerchantY{ 0 };
	};
} // namespace vn
