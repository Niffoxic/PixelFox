// pixelfox by niffoxic mit
#pragma once

#include <string_view>

#include "draw_list.h"

namespace pixel_engine
{
	enum class PETextAlign : uint8_t { Left, Center, Right };

	struct PETextStyle
	{
		PEPixel     color{ 0xFFFFFFFFu };
		PEPixel     shadow{ PackRGBA(0, 0, 0, 200) };  // zero alpha no shadow
		int         scale{ 1 };
		uint8_t     layer{ 200 };
		PETextAlign align{ PETextAlign::Left };
		int         lineSpacing{ 2 };
	};

	// builtin 5x7 pixel font
	class PEFont final
	{
	public:
		static constexpr int kGlyphW = 5;
		static constexpr int kGlyphH = 7;
		static constexpr int kAdvance = 6;

		PEFont();

		// widest line width px
		int Measure(std::string_view text, int scale = 1) const;
		int LineHeight(const PETextStyle& style) const { return (kGlyphH + style.lineSpacing) * style.scale; }

		// add ui text sprites
		int Draw(PEDrawList& list, std::string_view text, float x, float y, const PETextStyle& style = {}) const;

		// add world text sprites
		void DrawWorld(PEDrawList& list, std::string_view text, float x, float y, const PETextStyle& style, float sortY) const;

		const PEImage& Atlas() const noexcept { return m_atlas; }

	private:
		void Emit(std::vector<PESpriteCmd>& out, std::string_view text, float x, float y, const PETextStyle& style, float sortY, bool unlit) const;

	private:
		PEImage m_atlas;
	};
} // namespace pixel engine
