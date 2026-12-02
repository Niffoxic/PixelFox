// pixelfox by niffoxic mit
#include "pch.h"
#include "engine.h"

#include <algorithm>
#include <chrono>
#include <format>

#include "pixel_engine/gfx/presenter.h"
#include "pixel_engine/gfx/simd.h"
#include "pixel_engine/utilities/logger/logger.h"

namespace
{
	using Clock = std::chrono::steady_clock;

	double MsBetween(Clock::time_point a, Clock::time_point b)
	{
		return std::chrono::duration<double, std::milli>(b - a).count();
	}

	// letterbox maths for mouse
	bool WindowToFrame(int wx, int wy, int winW, int winH, int frameW, int frameH, float& fx, float& fy)
	{
		const int scale = std::max(1, std::min(winW / frameW, winH / frameH));
		float w = static_cast<float>(frameW * scale), h = static_cast<float>(frameH * scale);
		if (winW < frameW || winH < frameH)
		{
			const float s = std::min(static_cast<float>(winW) / frameW, static_cast<float>(winH) / frameH);
			w = frameW * s; h = frameH * s;
		}
		const float ox = std::floor((winW - w) * 0.5f), oy = std::floor((winH - h) * 0.5f);
		fx = (wx - ox) / w * frameW;
		fy = (wy - oy) / h * frameH;
		return fx >= 0.0f && fy >= 0.0f && fx < frameW && fy < frameH;
	}
}

pixel_engine::PEEngine::~PEEngine()
{
	Shutdown();
}

bool pixel_engine::PEEngine::MouseInFrame(float& x, float& y) const
{
	return WindowToFrame(m_input.MouseX(), m_input.MouseY(), m_window.ClientWidth(), m_window.ClientHeight(),
		m_desc.renderWidth, m_desc.renderHeight, x, y);
}

pixel_engine::PERenderStats pixel_engine::PEEngine::LastRenderStats() const
{
	std::lock_guard lock(m_mutex);
	return m_renderStats;
}

void pixel_engine::PEEngine::RequestScreenshot(const std::string& name)
{
	if (m_screenshotDir.empty()) return;
	std::string file = name;
	if (file.empty())
	{
		SYSTEMTIME t{}; GetLocalTime(&t);
		file = std::format("shot_{:04}{:02}{:02}_{:02}{:02}{:02}_{:03}", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
	}
	std::lock_guard lock(m_mutex);
	m_pendingShots.push_back({ m_screenshotDir + "/" + file + ".png" });
}

void pixel_engine::PEEngine::WaitForRenderIdle()
{
	std::unique_lock lock(m_mutex);
	m_cv.wait(lock, [&] { return (m_nPending < 0 && m_nRendering < 0) || m_bRenderFailed; });
}

void pixel_engine::PEEngine::Submit(uint32_t slot)
{
	std::unique_lock lock(m_mutex);
	// wait for previous frame
	m_cv.wait(lock, [&] { return m_nPending < 0 || m_bRenderFailed; });
	m_nPending = static_cast<int>(slot);
	lock.unlock();
	m_cv.notify_all();
}

void pixel_engine::PEEngine::RenderThreadMain()
{
	SetThreadDescription(GetCurrentThread(), L"PE Render");
	PEPresenter presenter;
	std::unique_ptr<PESoftRenderer> renderer;

	try
	{
		const bool ok = presenter.Init(m_window.Handle(), m_window.ClientWidth(), m_window.ClientHeight());
		if (ok) renderer = std::make_unique<PESoftRenderer>(*m_pJobs, m_desc.renderWidth, m_desc.renderHeight);
		{
			std::lock_guard lock(m_mutex);
			m_bRenderReady  = true;
			m_bRenderFailed = !ok;
		}
		m_cv.notify_all();
		if (!ok) return;

		uint32_t sizeVersion = m_window.SizeVersion();
		while (true)
		{
			int slot = -1;
			{
				std::unique_lock lock(m_mutex);
				m_cv.wait(lock, [&] { return m_bStopRender || m_nPending >= 0; });
				if (m_bStopRender) return;
				slot = m_nPending;
				m_nPending = -1;
				m_nRendering = slot;
			}
			m_cv.notify_all(); // main may submit next

			if (const uint32_t v = m_window.SizeVersion(); v != sizeVersion)
			{
				sizeVersion = v;
				presenter.Resize(m_window.ClientWidth(), m_window.ClientHeight());
			}

			renderer->Render(m_lists[slot]);
			presenter.Present(renderer->Output(), renderer->OutputWidth(), renderer->OutputHeight(), m_bVSync.load());

			std::vector<std::string> shots;
			{
				std::lock_guard lock(m_mutex);
				if (!m_pendingShots.empty()) { shots = std::move(m_pendingShots.front()); m_pendingShots.pop_front(); }
			}
			if (!shots.empty())
			{
				if (!PEImage::SavePNG(shots[0], renderer->Output(), renderer->OutputWidth(), renderer->OutputHeight()))
					logger::warning("PEEngine: screenshot failed ({})", shots[0]);
				for (size_t i = 1; i < shots.size(); ++i) CopyFileA(shots[0].c_str(), shots[i].c_str(), FALSE);
			}

			{
				std::lock_guard lock(m_mutex);
				m_renderStats = renderer->Stats();
				m_nRendering = -1;
			}
			m_cv.notify_all();
		}
	}
	catch (...)
	{
		std::lock_guard lock(m_mutex);
		m_renderError   = std::current_exception();
		m_bRenderFailed = true;
		m_bRenderReady  = true;
		m_nRendering    = -1;
		m_nPending      = -1;
	}
	m_cv.notify_all();
}

int pixel_engine::PEEngine::Run(PEGame& game, const PEEngineDesc& desc)
{
	m_desc = desc;
	m_bVSync = desc.vsync;

	auto phase = Clock::now();
	auto lap = [&](const char* name)
	{
		const auto now = Clock::now();
		m_startupReport += std::format("{}{} {:.0f} ms", m_startupReport.empty() ? "" : ", ", name, MsBetween(phase, now));
		phase = now;
	};

	if (!m_window.Create(desc.window)) { logger::error("PEEngine: window creation failed"); return 1; }
	m_window.SetMessageHook([this](UINT msg, WPARAM w, LPARAM l) { m_input.OnMessage(msg, w, l); });
	lap("window");
	m_pJobs = std::make_unique<PEJobSystem>(desc.workerThreads);
	lap("jobs");
	if (!m_audio.Init()) logger::warning("PEEngine: running without sound");
	lap("audio");

	m_renderThread = std::thread([this] { RenderThreadMain(); });
	{
		std::unique_lock lock(m_mutex);
		m_cv.wait(lock, [&] { return m_bRenderReady; });
		if (m_bRenderFailed)
		{
			lock.unlock();
			Shutdown();
			logger::error("PEEngine: renderer failed to start");
			return 1;
		}
	}

	lap("renderer");

	try
	{
		if (!game.OnInit(*this)) { Shutdown(); return 1; }

		const double step = 1.0 / desc.tickRate;
		double accumulator = 0.0;
		auto last = Clock::now();
		uint32_t slot = 0;

		while (!m_bQuit && m_window.PumpMessages())
		{
			{
				std::lock_guard lock(m_mutex);
				if (m_renderError) std::rethrow_exception(m_renderError);
			}

			const auto frameStart = Clock::now();
			const double dt = std::min(std::chrono::duration<double>(frameStart - last).count(), 0.25);
			last = frameStart;
			accumulator += dt;

			PEFrameTimings timings{};
			timings.frameMs = dt * 1000.0;

			// fixed ticks capped catchup
			const auto tickStart = Clock::now();
			int ticks = 0;
			while (accumulator >= step && ticks < 5)
			{
				m_input.BeginTick();
				// engine level keys
				if (m_input.KeyPressed(VK_F3)) m_bProfiler = !m_bProfiler;
				if (m_input.KeyPressed(VK_F11)) m_window.SetFullscreen(!m_window.IsFullscreen());
				if (m_input.KeyPressed(VK_F12)) RequestScreenshot();
				game.OnFixedUpdate(*this, static_cast<float>(step));
				m_dTime += step;
				accumulator -= step;
				++ticks;
			}
			if (ticks == 5) accumulator = 0.0;
			timings.ticks  = ticks;
			timings.tickMs = MsBetween(tickStart, Clock::now());

			// wait for free slot
			const auto waitStart = Clock::now();
			{
				std::unique_lock lock(m_mutex);
				m_cv.wait(lock, [&] { return (m_nRendering != static_cast<int>(slot) && m_nPending != static_cast<int>(slot)) || m_bRenderFailed; });
			}
			timings.waitMs = MsBetween(waitStart, Clock::now());

			const auto buildStart = Clock::now();
			PEDrawList& list = m_lists[slot];
			list.Clear();
			game.OnBuildFrame(*this, list, static_cast<float>(accumulator / step));
			if (m_bProfiler) DrawProfiler(list);
			timings.buildMs = MsBetween(buildStart, Clock::now());

			Submit(slot);
			slot ^= 1u;

			// record one file per tick
			if (!m_recordDir.empty() && ticks > 0)
			{
				std::lock_guard lock(m_mutex);
				std::vector<std::string> names;
				for (int k = 0; k < ticks; ++k)
					names.push_back(std::format("{}/frame_{:06}.png", m_recordDir, m_nRecordFrame++));
				m_pendingShots.push_back(std::move(names));
			}

			// update stats
			m_dTickAccumMs += timings.tickMs; m_nTickAccum += ticks; m_dTickWindow += dt;
			if (m_dTickWindow >= 0.5)
			{
				m_dTickAvgMs = m_nTickAccum ? m_dTickAccumMs / m_nTickAccum : 0.0;
				m_dTickAccumMs = 0; m_nTickAccum = 0; m_dTickWindow = 0;
			}
			m_lastTimings = timings;
			m_fFps = m_fFps * 0.95f + static_cast<float>(1000.0 / std::max(timings.frameMs, 0.01)) * 0.05f;
			m_frameHistory[m_nHistoryPos]  = static_cast<float>(timings.frameMs);
			m_renderHistory[m_nHistoryPos] = static_cast<float>(LastRenderStats().totalMs);
			m_nHistoryPos = (m_nHistoryPos + 1) % kHistory;
		}

		WaitForRenderIdle();
		game.OnShutdown(*this);
	}
	catch (...)
	{
		// stop render thread first
		Shutdown();
		throw;
	}

	Shutdown();
	std::lock_guard lock(m_mutex);
	if (m_renderError) std::rethrow_exception(m_renderError);
	return 0;
}

void pixel_engine::PEEngine::Shutdown()
{
	{
		std::lock_guard lock(m_mutex);
		m_bStopRender = true;
	}
	m_cv.notify_all();
	if (m_renderThread.joinable()) m_renderThread.join();
}

void pixel_engine::PEEngine::DrawProfiler(PEDrawList& list)
{
	const PERenderStats rs = LastRenderStats();
	const PEFrameTimings& ft = m_lastTimings;

	constexpr float x = 4.0f, y = 4.0f, w = 196.0f;
	const std::string text = std::format(
		"{:.0f} FPS  frame {:.2f} ms\n"
		"render {:.2f} ms  {} threads {}\n"
		" geo {:.2f} shd {:.2f} lit {:.2f}\n"
		" blm {:.2f} cmp {:.2f} ui {:.2f}\n"
		"logic {:.3f} ms/tick  build {:.2f}\n"
		"sprites {}/{}  lights {}",
		m_fFps, ft.frameMs, rs.totalMs, rs.threads, simd::IsAVX2Active() ? "AVX2" : "scalar",
		rs.geometryMs, rs.shadowMs, rs.lightingMs, rs.bloomMs, rs.compositeMs, rs.uiMs,
		m_dTickAvgMs, ft.buildMs, rs.visibleSprites, rs.sprites, rs.lights);

	PETextStyle style{};
	style.layer = 250;
	style.color = PackRGBA(230, 230, 210);
	const float textH = static_cast<float>(6 * m_font.LineHeight(style));
	constexpr float graphH = 28.0f;

	list.uiRects.push_back({ x - 2, y - 2, w, textH + graphH + 8, PackRGBA(0, 0, 0, 170), 249 });
	m_font.Draw(list, text, x, y, style);

	// frame time graph
	const float gy = y + textH + 4.0f;
	const float barW = (w - 4.0f) / kHistory;
	for (int i = 0; i < kHistory; ++i)
	{
		const int idx = (m_nHistoryPos + i) % kHistory;
		const float fh = std::min(m_frameHistory[idx] / 33.3f, 1.0f) * graphH;
		const float rh = std::min(m_renderHistory[idx] / 33.3f, 1.0f) * graphH;
		const float bx = x + i * barW;
		list.uiRects.push_back({ bx, gy + graphH - fh, std::max(barW, 1.0f), fh, PackRGBA(90, 90, 110, 220), 250 });
		list.uiRects.push_back({ bx, gy + graphH - rh, std::max(barW, 1.0f), rh, PackRGBA(80, 200, 120, 255), 251 });
	}
	list.uiRects.push_back({ x, gy + graphH * 0.5f, w - 4.0f, 1.0f, PackRGBA(220, 80, 80, 200), 252 });
}
