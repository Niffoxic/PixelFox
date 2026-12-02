// pixelfox by niffoxic mit
#pragma once

#include <cstdint>
#include <vector>

#include "image.h"

namespace pixel_engine
{
	struct PEColor
	{
		float r{ 1.0f }, g{ 1.0f }, b{ 1.0f };
	};

	enum PESpriteFlags : uint16_t
	{
		SpriteFlag_None     = 0,
		SpriteFlag_FlipX    = 1 << 0,
		SpriteFlag_FlipY    = 1 << 1,
		SpriteFlag_Unlit    = 1 << 2, // unlit full brightness
		SpriteFlag_Additive = 1 << 3, // additive colour blend
		SpriteFlag_Flash    = 1 << 4, // solid tint hit flash
	};

	// one world or ui sprite
	struct PESpriteCmd
	{
		const PEImage* image{ nullptr };
		int16_t  srcX{ 0 }, srcY{ 0 }, srcW{ 0 }, srcH{ 0 };
		float    x{ 0.0f }, y{ 0.0f };      // destination top left
		float    scale{ 1.0f };
		float    rotation{ 0.0f };          // radians around centre
		float    sortY{ 0.0f };
		PEPixel  tint{ 0xFFFFFFFFu };       // multiplies colour and alpha
		float    emissive{ 0.0f };          // self glow amount
		uint16_t flags{ SpriteFlag_None };
		uint8_t  layer{ 0 };
	};

	struct PERectCmd
	{
		float   x{ 0.0f }, y{ 0.0f }, w{ 0.0f }, h{ 0.0f };
		PEPixel color{ 0xFFFFFFFFu };       // premultiplied colour
		uint8_t layer{ 0 };
	};

	struct PELightCmd
	{
		float   x{ 0.0f }, y{ 0.0f };       // world pixels
		float   height{ 24.0f };            // height above ground px
		float   radius{ 96.0f };
		float   intensity{ 1.0f };
		PEColor color{};
		bool    castShadows{ true };
		float   shadowStrength{ 1.0f };     // one is fully dark
		float   flicker{ 0.0f };            // torch flicker amount
	};

	// coarse shadow occupancy grid
	struct PEShadowGrid
	{
		const uint8_t* cells{ nullptr };
		int   width{ 0 }, height{ 0 };
		int   cellSize{ 8 };
		float originX{ 0.0f }, originY{ 0.0f }; // world pos of cell zero
	};

	struct PEPostSettings
	{
		float   exposure{ 1.0f };
		float   bloomThreshold{ 0.8f };
		float   bloomIntensity{ 0.6f };
		float   vignette{ 0.35f };
		float   saturation{ 1.0f };
		float   contrast{ 1.05f };
		PEColor lift { 0.0f, 0.0f, 0.0f };  // shadows tint
		PEColor gain { 1.0f, 1.0f, 1.0f };  // highlights tint
		bool    dither{ true };             // ordered palette dither
		int     ditherLevels{ 24 };         // levels per channel
		bool    crt{ false };               // scanlines and aperture mask
		bool    lighting{ true };
		bool    shadows{ true };
	};

	// full frame render input
	struct PEDrawList
	{
		float cameraX{ 0.0f }, cameraY{ 0.0f };   // world pos of screen corner
		float time{ 0.0f };
		PEPixel clearColor{ PackRGBA(12, 10, 18) };
		PEColor ambient{ 0.25f, 0.24f, 0.32f };

		std::vector<PESpriteCmd> worldSprites;
		std::vector<PELightCmd>  lights;
		std::vector<PESpriteCmd> uiSprites;
		std::vector<PERectCmd>   uiRects;

		PEShadowGrid   shadowGrid{};
		PEPostSettings post{};

		void Clear()
		{
			worldSprites.clear();
			lights.clear();
			uiSprites.clear();
			uiRects.clear();
			shadowGrid = {};
		}
	};
} // namespace pixel engine
