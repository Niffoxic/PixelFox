// pixelfox by niffoxic mit
#pragma once

#include <array>
#include <deque>
#include <atomic>
#include <condition_variable>
#include <exception>
#include <memory>
#include <mutex>
#include <thread>

#include "pixel_engine/audio/audio.h"
#include "pixel_engine/gfx/draw_list.h"
#include "pixel_engine/gfx/font.h"
#include "pixel_engine/gfx/soft_renderer.h"
#include "pixel_engine/jobs/job_system.h"
#include "pixel_engine/platform/input.h"
#include "pixel_engine/platform/window.h"

namespace pixel_engine
{
	class PEEngine;

	// game callbacks main thread
	class PEGame
	{
	public:
		virtual ~PEGame() = default;
		virtual bool OnInit(PEEngine& engine) = 0;
		// fixed rate simulation step
		virtual void OnFixedUpdate(PEEngine& engine, float dt) = 0;
		// fill next frame draw list
		virtual void OnBuildFrame(PEEngine& engine, PEDrawList& list, float alpha) = 0;
		virtual void OnShutdown(PEEngine& engine) { (void)engine; }
	};

	struct PEEngineDesc
	{
		PEWindowDesc window{};
		int   renderWidth { 640 };
		int   renderHeight{ 360 };
		float tickRate    { 60.0f };
		bool  vsync       { true };
		int   workerThreads{ -1 };   // negative means per core
	};

	struct PEFrameTimings
	{
		double frameMs{ 0.0 };   // wall time between frames
		double tickMs { 0.0 };   // game logic this frame
		double buildMs{ 0.0 };   // building the draw list
		double waitMs { 0.0 };   // waiting for render thread
		int    ticks  { 0 };
	};

	class PEEngine final
	{
	public:
		PEEngine() = default;
		~PEEngine();

		PEEngine(const PEEngine&)            = delete;
		PEEngine& operator=(const PEEngine&) = delete;

		// run until window closes
		int Run(PEGame& game, const PEEngineDesc& desc);
		void Quit() noexcept { m_bQuit = true; }

		PEWindow&       Window()       noexcept { return m_window; }
		PEInput&        Input()        noexcept { return m_input; }
		PEAudio&        Audio()        noexcept { return m_audio; }
		PEJobSystem&    Jobs()         noexcept { return *m_pJobs; }
		const PEFont&   Font()   const noexcept { return m_font; }

		int   RenderWidth () const noexcept { return m_desc.renderWidth; }
		int   RenderHeight() const noexcept { return m_desc.renderHeight; }
		float TickDelta   () const noexcept { return 1.0f / m_desc.tickRate; }
		double Time       () const noexcept { return m_dTime; }

		void SetVSync(bool on) noexcept { m_bVSync = on; }
		bool VSync() const noexcept { return m_bVSync; }

		// save next frame png
		void SetScreenshotDirectory(std::string dir) { m_screenshotDir = std::move(dir); }
		void RequestScreenshot(const std::string& name = {});

		// record frame per tick
		void StartRecording(std::string dir) { m_recordDir = std::move(dir); m_nRecordFrame = 0; }
		void StopRecording() { m_recordDir.clear(); }
		bool Recording() const noexcept { return !m_recordDir.empty(); }

		void SetProfilerVisible(bool on) noexcept { m_bProfiler = on; }
		bool ProfilerVisible() const noexcept { return m_bProfiler; }

		// mouse in render pixels
		bool MouseInFrame(float& x, float& y) const;

		// wait for all frames
		void WaitForRenderIdle();

		PERenderStats  LastRenderStats() const;
		PEFrameTimings LastFrameTimings() const noexcept { return m_lastTimings; }
		float          SmoothedFPS() const noexcept { return m_fFps; }

		// startup phase timings
		const std::string& StartupReport() const noexcept { return m_startupReport; }

	private:
		void RenderThreadMain();
		void Submit(uint32_t slot);
		void DrawProfiler(PEDrawList& list);
		void Shutdown();

	private:
		PEEngineDesc m_desc{};
		PEWindow     m_window;
		PEInput      m_input;
		PEAudio      m_audio;
		PEFont       m_font;
		std::unique_ptr<PEJobSystem> m_pJobs;

		// render thread state
		std::thread             m_renderThread;
		mutable std::mutex      m_mutex;
		std::condition_variable m_cv;
		std::array<PEDrawList, 2> m_lists;
		int                     m_nPending{ -1 };    // slot awaiting render
		int                     m_nRendering{ -1 };  // slot being rendered
		bool                    m_bStopRender{ false };
		bool                    m_bRenderReady{ false };
		bool                    m_bRenderFailed{ false };
		std::exception_ptr      m_renderError;
		PERenderStats           m_renderStats{};
		std::atomic<bool>       m_bVSync{ true };
		std::string             m_screenshotDir;
		// pending frame file paths
		std::deque<std::vector<std::string>> m_pendingShots;
		std::string             m_recordDir;
		uint64_t                m_nRecordFrame{ 0 };

		std::atomic<bool> m_bQuit{ false };
		bool   m_bProfiler{ false };
		double m_dTime{ 0.0 };
		float  m_fFps{ 0.0f };
		PEFrameTimings m_lastTimings{};
		std::string    m_startupReport;

		static constexpr int kHistory = 120;
		std::array<float, kHistory> m_frameHistory{};
		std::array<float, kHistory> m_renderHistory{};
		int m_nHistoryPos{ 0 };

		// avg logic cost per tick
		double m_dTickAccumMs{ 0 }, m_dTickAvgMs{ 0 };
		int    m_nTickAccum{ 0 };
		double m_dTickWindow{ 0 };
	};
} // namespace pixel engine
