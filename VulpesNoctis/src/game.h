// vulpes noctis mit license
#pragma once

#include <memory>
#include <string>
#include <vector>

#include <flecs.h>

#include "core/assets.h"
#include "core/context.h"
#include "core/sound_bank.h"
#include "fx/fx.h"
#include "pixel_engine/app/engine.h"
#include "ui/dialogue.h"
#include "world/tilemap.h"

namespace vn
{
	struct Settings
	{
		bool fullscreen{ false };
		bool vsync{ true };
		bool crt{ false };
		bool dither{ true };
		bool shadows{ true };
		bool screenShake{ true };
		bool showFps{ false };
		int  musicVolume{ 7 }; // zero to ten
		int  sfxVolume{ 8 };

		bool Load(const std::string& path);
		bool Save(const std::string& path) const;
	};

	// load all art
	void LoadGameArt(Assets& assets, GameContext& ctx);

	// fill anim set
	bool LoadSheetAnimSet(Assets& assets, AnimSet& set, const std::string& folder);

	class Game final : public pixel_engine::PEGame
	{
	public:
		bool OnInit(pixel_engine::PEEngine& engine) override;
		void OnFixedUpdate(pixel_engine::PEEngine& engine, float dt) override;
		void OnBuildFrame(pixel_engine::PEEngine& engine, pixel_engine::PEDrawList& list, float alpha) override;
		void OnShutdown(pixel_engine::PEEngine& engine) override;

	private:
		enum class Screen { Title, Playing, Paused, Settings, Dead, Dialogue, Skills, Shop, Credits };

		// game flow
		void StartWorld(bool continueSave);
		void Respawn();
		void SaveProgress();
		void Go(Screen s);
		void UpdatePlaying(float dt);
		void UpdateInteraction();
		void UpdateStory();
		void UpdateCamera(float dt, bool snap);
		void UpdateMenu(int itemCount, int& cursor);
		void ApplySettings();
		void SetupDialogueHooks();
		bool CheckCondition(const std::string& cond) const;
		void RunAction(const std::string& action);

		// drawing helpers
		void DrawWorld(pixel_engine::PEDrawList& list, float alpha);
		void DrawHud(pixel_engine::PEDrawList& list);
		void DrawTitle(pixel_engine::PEDrawList& list);
		void DrawMenu(pixel_engine::PEDrawList& list, const std::string& title, const std::vector<std::string>& items, int cursor, float y);
		void DrawSkills(pixel_engine::PEDrawList& list);
		void DrawShop(pixel_engine::PEDrawList& list);
		void DrawQuestLog(pixel_engine::PEDrawList& list, float x, float y);
		void DrawCredits(pixel_engine::PEDrawList& list);
		void DrawCursor(pixel_engine::PEDrawList& list);
		void Bar(pixel_engine::PEDrawList& list, float x, float y, float w, float h, float t, pixel_engine::PEPixel fill, pixel_engine::PEPixel back);
		std::vector<std::string> SettingsItems() const;

		// input screens
		void UpdateSkills();
		void UpdateShop();
		void UpdateSettings();

	private:
		pixel_engine::PEEngine* m_pEngine{ nullptr };
		std::unique_ptr<Assets> m_pAssets;
		std::unique_ptr<flecs::world> m_pWorld;
		TileMap     m_map;
		Fx          m_fx;
		SoundBank   m_sound;
		Dialogue    m_dialogue;
		GameContext m_ctx;
		Settings    m_settings;
		std::string m_settingsPath;
		std::string m_bindingsPath;
		std::string m_savePath;

		Screen m_screen{ Screen::Title };
		Screen m_settingsReturn{ Screen::Title };
		int    m_nCursor{ 0 };
		int    m_nSkillCol{ 0 }, m_nSkillRow{ 0 };
		float  m_fScreenTime{ 0 };
		float  m_fCamX{ 0 }, m_fCamY{ 0 }; // smoothed camera centre
		float  m_fPrevCamX{ 0 }, m_fPrevCamY{ 0 };
		float  m_fBossBar{ 0 };
		bool   m_bDevMode{ false }; // dev debug keys
		bool   m_bGodMode{ false }; // dev god mode
		bool   m_bHasSave{ false };
		bool   m_bPendingShop{ false };
		bool   m_bPendingCredits{ false };
		float  m_fIntroTimer{ 0 };
		flecs::entity m_boss{};
		flecs::entity m_focusEnemy{}; // big health bar target
	};
} // namespace vn
