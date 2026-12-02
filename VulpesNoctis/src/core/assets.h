// vulpes noctis mit license
#pragma once

#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "pixel_engine/gfx/image.h"

namespace vn
{
	using pixel_engine::PEImage;
	using pixel_engine::PEPixel;

	// frame strip in image
	struct Clip
	{
		const PEImage* image{ nullptr };
		int   originX{ 0 }, originY{ 0 }; // first frame top left
		int   stepX{ -1 }, stepY{ 0 }; // offset between frames
		int   frameW{ 0 }, frameH{ 0 };
		int   frames{ 0 };
		float pivotX{ -1 }, pivotY{ -1 }; // feet pivot in frame
		float fps{ 10.0f };
		bool  loop{ true };

		bool Valid() const noexcept { return image && frames > 0; }
		float Duration() const noexcept { return frames / fps; }
		int FrameX(int frame) const noexcept { return originX + frame * (stepX < 0 ? frameW : stepX); }
		int FrameY(int frame) const noexcept { return originY + frame * stepY; }

		int FrameAt(float t) const noexcept
		{
			if (frames <= 0) return 0;
			const int f = static_cast<int>(t * fps);
			return loop ? f % frames : (f < frames ? f : frames - 1);
		}
	};

	enum class Dir4 : uint8_t { Down, Up, Left, Right };

	// clips in four directions
	struct AnimSet
	{
		enum ClipId : uint8_t { Idle, Walk, Attack, Dash, Hurt, Death, Cast, ClipCount };
		Clip clips[ClipCount][4]{};
		bool mirrorLeft[ClipCount]{}; // left drawn as flipped
		int  pivotX{ 0 }, pivotY{ 0 }; // feet position in frame

		const Clip& Get(ClipId c, Dir4 d) const noexcept
		{
			const Clip& want = clips[c][static_cast<int>(d)];
			if (want.Valid()) return want;
			const Clip& idle = clips[Idle][static_cast<int>(d)];
			return idle.Valid() ? idle : clips[Idle][static_cast<int>(Dir4::Right)];
		}
	};

	// owns all game images
	class Assets final
	{
	public:
		explicit Assets(std::filesystem::path root);

		const PEImage* Image(const std::string& relativePath, bool normals = true);

		// load sheet animations
		std::unordered_map<std::string, Clip> LoadSheet(const std::string& relativeBase, bool loop);

		// cut rect from sheet
		const PEImage* Crop(const std::string& sheet, int x, int y, int w, int h);

		// keep code built image
		const PEImage* Adopt(const std::string& key, std::unique_ptr<PEImage> image);
		const PEImage* Find(const std::string& key) const;

		const std::filesystem::path& Root() const noexcept { return m_root; }

	private:
		std::filesystem::path m_root;
		std::unordered_map<std::string, std::unique_ptr<PEImage>> m_images;
		// replaced images stay alive
		std::vector<std::unique_ptr<PEImage>> m_retired;
	};

	// procedural art helpers
	namespace procedural
	{
		std::unique_ptr<PEImage> MakeSoftCircle(int size, PEPixel color); // glows and shadows
		std::unique_ptr<PEImage> MakeSlashArc(int size); // sword swing
		std::unique_ptr<PEImage> MakeBolt(int size); // spell projectile
		std::unique_ptr<PEImage> MakePixel(); // white pixel for particles
		std::unique_ptr<PEImage> MakeTorch(); // wall torch
		std::unique_ptr<PEImage> MakeShrine(); // checkpoint shrine
		std::unique_ptr<PEImage> MakeGateRune(); // sealed barrier column
	}
} // namespace vn
