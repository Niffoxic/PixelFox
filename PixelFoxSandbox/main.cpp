// pixelfox by niffoxic mit
// renderer sandbox and benchmark

#include <Windows.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <format>
#include <memory>
#include <random>
#include <string>
#include <vector>

#include "pixel_engine/gfx/draw_list.h"
#include "pixel_engine/gfx/image.h"
#include "pixel_engine/gfx/presenter.h"
#include "pixel_engine/gfx/simd.h"
#include "pixel_engine/gfx/soft_renderer.h"
#include "pixel_engine/jobs/job_system.h"

using namespace pixel_engine;

namespace
{
	constexpr int kWidth  = 640;
	constexpr int kHeight = 360;
	constexpr int kWorldW = 2048;
	constexpr int kWorldH = 2048;
	constexpr int kCell   = 8;

	bool g_bRunning = true;
	bool g_bResized = false;
	int  g_nClientW = kWidth * 3, g_nClientH = kHeight * 3;
	bool g_keys[256]{};

	LRESULT CALLBACK WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
	{
		switch (msg)
		{
		case WM_CLOSE:   g_bRunning = false; return 0;
		case WM_SIZE:    g_nClientW = LOWORD(lParam); g_nClientH = HIWORD(lParam); g_bResized = true; return 0;
		case WM_KEYDOWN: if (!(lParam & (1 << 30))) g_keys[wParam & 0xFF] = true; return 0;
		default:         return DefWindowProcA(hWnd, msg, wParam, lParam);
		}
	}

	struct Mover
	{
		float x, y, vx, vy, phase;
		int   kind;
	};

	struct Scene
	{
		// ninja adventure cc0 art
		std::unique_ptr<PEImage> floor; // grass ground tileset
		std::unique_ptr<PEImage> nature; // trees and rocks
		std::unique_ptr<PEImage> walker; // four by four walk
		std::unique_ptr<PEImage> ember; // additive burning skull
		struct Rect { int x, y, w, h; };
		std::vector<Rect> props;

		struct Prop { float x, y; int image; };
		std::vector<Prop>    placed;
		std::vector<Mover>   movers;
		std::vector<uint8_t> shadowCells;
		int gridW{ kWorldW / kCell }, gridH{ kWorldH / kCell };

		struct Torch { float x, y; PEColor color; };
		std::vector<Torch> torches;
	};

	std::unique_ptr<PEImage> Load(const std::filesystem::path& p, bool normals)
	{
		auto img = PEImage::LoadPNG(p.string());
		if (img && normals) img->GenerateNormals();
		return img;
	}

	bool BuildScene(Scene& s, const std::filesystem::path& assets, int moverCount)
	{
		const auto art = assets / "art";
		s.floor  = Load(art / "tiles" / "floor.png", true);
		s.nature = Load(art / "tiles" / "nature.png", true);
		s.walker = Load(art / "enemies" / "gloomkin" / "walk.png", true);
		s.ember  = Load(art / "enemies" / "emberskull" / "walk.png", false);
		if (!s.floor || !s.nature || !s.walker || !s.ember) return false;
		// two trees and rock
		s.props = { { 0, 0, 32, 32 }, { 32, 0, 32, 32 }, { 256, 128, 32, 32 } };

		std::mt19937 rng(1337);
		std::uniform_real_distribution<float> ux(64.0f, kWorldW - 128.0f), uy(64.0f, kWorldH - 128.0f), uv(-40.0f, 40.0f), u01(0.0f, 1.0f);

		s.shadowCells.assign(static_cast<size_t>(s.gridW) * s.gridH, 0u);
		for (int i = 0; i < 140; ++i)
		{
			const int image = static_cast<int>(rng() % s.props.size());
			const float x = ux(rng), y = uy(rng);
			s.placed.push_back({ x, y, image });

			// prop base blocks light
			const auto& r = s.props[image];
			const int x0 = static_cast<int>((x + r.w * 0.3f) / kCell);
			const int x1 = static_cast<int>((x + r.w * 0.7f) / kCell);
			const int y0 = static_cast<int>((y + r.h * 0.65f) / kCell);
			const int y1 = static_cast<int>((y + r.h * 0.95f) / kCell);
			for (int cy = std::max(y0, 0); cy <= std::min(y1, s.gridH - 1); ++cy)
				for (int cx = std::max(x0, 0); cx <= std::min(x1, s.gridW - 1); ++cx)
					s.shadowCells[static_cast<size_t>(cy) * s.gridW + cx] = 1u;
		}

		s.movers.resize(static_cast<size_t>(moverCount));
		for (auto& m : s.movers) m = { ux(rng), uy(rng), uv(rng), uv(rng), u01(rng) * 10.0f, static_cast<int>(rng() % 4) };

		const PEColor palette[] = { { 1.0f, 0.55f, 0.2f }, { 0.35f, 0.6f, 1.0f }, { 0.7f, 0.3f, 1.0f }, { 0.3f, 1.0f, 0.55f } };
		for (int i = 0; i < 48; ++i)
			s.torches.push_back({ ux(rng), uy(rng), palette[i % 4] });
		return true;
	}

	void Simulate(Scene& s, float dt)
	{
		for (auto& m : s.movers)
		{
			m.x += m.vx * dt; m.y += m.vy * dt; m.phase += dt;
			if (m.x < 0 || m.x > kWorldW - 64) m.vx = -m.vx;
			if (m.y < 0 || m.y > kWorldH - 64) m.vy = -m.vy;
		}
	}

	void BuildDrawList(const Scene& s, PEDrawList& dl, float camX, float camY, float time, size_t moverCount)
	{
		dl.Clear();
		dl.cameraX = camX; dl.cameraY = camY; dl.time = time;
		dl.ambient = { 0.18f, 0.17f, 0.26f };

		// grass ground tiles
		for (int ty = static_cast<int>(camY) / 16; ty <= static_cast<int>(camY + kHeight) / 16; ++ty)
			for (int tx = static_cast<int>(camX) / 16; tx <= static_cast<int>(camX + kWidth) / 16; ++tx)
			{
				PESpriteCmd c{};
				c.image = s.floor.get();
				c.srcX = static_cast<int16_t>(176 + ((tx * 7 + ty * 3) % 3) * 16); c.srcY = 192; c.srcW = 16; c.srcH = 16;
				c.x = static_cast<float>(tx * 16); c.y = static_cast<float>(ty * 16);
				c.layer = 0;
				dl.worldSprites.push_back(c);
			}

		for (const auto& p : s.placed)
		{
			const auto& r = s.props[p.image];
			PESpriteCmd c{};
			c.image = s.nature.get(); c.srcX = static_cast<int16_t>(r.x); c.srcY = static_cast<int16_t>(r.y);
			c.srcW = static_cast<int16_t>(r.w); c.srcH = static_cast<int16_t>(r.h);
			c.x = p.x; c.y = p.y; c.layer = 1; c.sortY = p.y + r.h;
			dl.worldSprites.push_back(c);
		}

		for (size_t i = 0; i < std::min(moverCount, s.movers.size()); ++i)
		{
			const Mover& m = s.movers[i];
			// column facing row frame
			const int dir = std::fabs(m.vx) > std::fabs(m.vy) ? (m.vx < 0 ? 2 : 3) : (m.vy < 0 ? 1 : 0);
			PESpriteCmd c{};
			c.image = s.walker.get();
			c.srcX = static_cast<int16_t>(dir * 16); c.srcY = static_cast<int16_t>((static_cast<int>(m.phase * 8.0f) % 4) * 16);
			c.srcW = 16; c.srcH = 16;
			c.x = m.x; c.y = m.y; c.layer = 1; c.sortY = m.y + 16.0f;
			if (m.kind == 3) c.tint = PackRGBA(200, 255, 200);
			dl.worldSprites.push_back(c);
		}

		// torch skull and light
		for (size_t i = 0; i < s.torches.size(); ++i)
		{
			const auto& t = s.torches[i];
			PELightCmd l{};
			l.x = t.x; l.y = t.y; l.radius = 110.0f; l.intensity = 1.6f; l.color = t.color; l.flicker = 0.25f; l.height = 18.0f;
			dl.lights.push_back(l);

			PESpriteCmd c{};
			c.image = s.ember.get(); c.srcW = 16; c.srcH = 16;
			c.srcY = static_cast<int16_t>((static_cast<int>(time * 8.0f + i) % 4) * 16);
			c.x = t.x - 8.0f; c.y = t.y - 12.0f; c.layer = 2; c.sortY = t.y;
			c.emissive = 1.0f; c.flags = SpriteFlag_Unlit | SpriteFlag_Additive;
			dl.worldSprites.push_back(c);
		}

		// camera following light
		PELightCmd p{};
		p.x = camX + kWidth * 0.5f; p.y = camY + kHeight * 0.5f; p.radius = 150.0f; p.intensity = 1.2f;
		p.color = { 1.0f, 0.9f, 0.75f }; p.height = 30.0f;
		dl.lights.push_back(p);

		dl.shadowGrid = { s.shadowCells.data(), s.gridW, s.gridH, kCell, 0.0f, 0.0f };
		dl.post.lift = { 0.02f, 0.0f, 0.05f };
		dl.post.gain = { 1.05f, 1.0f, 0.95f };
		dl.post.saturation = 1.1f;
	}

	void CameraPath(float t, float& x, float& y)
	{
		x = 700.0f + std::cos(t * 0.15f) * 600.0f;
		y = 800.0f + std::sin(t * 0.11f) * 600.0f;
	}

	int RunBenchmark(Scene& s, const char* csvPath)
	{
		struct Config { const char* name; uint32_t threads; bool avx; bool lighting; bool shadows; float bloom; bool crt; };
		// raster threads incl caller
		const uint32_t all = std::max(3u, std::thread::hardware_concurrency()) - 1u;
		const Config configs[] =
		{
			{ "1 thread, scalar, full",      1, false, true,  true,  0.6f, false },
			{ "1 thread, AVX2, full",        1, true,  true,  true,  0.6f, false },
			{ "all threads, scalar, full", all, false, true,  true,  0.6f, false },
			{ "4 threads, AVX2, full",       4, true,  true,  true,  0.6f, false },
			{ "8 threads, AVX2, full",       8, true,  true,  true,  0.6f, false },
			{ "16 threads, AVX2, full",     16, true,  true,  true,  0.6f, false },
			{ "all threads, AVX2, full",   all, true,  true,  true,  0.6f, false },
			{ "default (1/core), AVX2",      0, true,  true,  true,  0.6f, false },
			{ "default, no lighting",        0, true,  false, false, 0.0f, false },
			{ "default, full + CRT",         0, true,  true,  true,  0.6f, true  },
		};

		FILE* csv = csvPath ? std::fopen(csvPath, "w") : nullptr;
		if (csv) std::fprintf(csv, "config,threads,avg_ms,p99_ms,fps,bin,geometry,shadow,lighting,bloom,composite,crt\n");
		std::printf("%-28s %7s %8s %8s %8s | %6s %6s %6s %6s %6s %6s\n", "config", "threads", "avg ms", "p99 ms", "fps",
			"geom", "shadow", "light", "bloom", "comp", "crt");

		PEDrawList dl;
		constexpr int kWarmup = 30, kFrames = 300;
		for (const Config& c : configs)
		{
			PEJobSystem jobs(c.threads == 0 ? -1 : static_cast<int>(c.threads) - 1);
			PESoftRenderer renderer(jobs, kWidth, kHeight);
			simd::SetAVX2Enabled(c.avx);

			std::vector<double> times;
			PERenderStats sum{};
			for (int f = 0; f < kWarmup + kFrames; ++f)
			{
				const float t = f / 60.0f;
				float cx, cy; CameraPath(t, cx, cy);
				Simulate(s, 1.0f / 60.0f);
				BuildDrawList(s, dl, cx, cy, t, s.movers.size());
				dl.post.lighting = c.lighting; dl.post.shadows = c.shadows; dl.post.bloomIntensity = c.bloom; dl.post.crt = c.crt;
				renderer.Render(dl);
				if (f < kWarmup) continue;
				const PERenderStats& st = renderer.Stats();
				times.push_back(st.totalMs);
				sum.geometryMs += st.geometryMs; sum.shadowMs += st.shadowMs; sum.lightingMs += st.lightingMs;
				sum.bloomMs += st.bloomMs; sum.compositeMs += st.compositeMs; sum.crtMs += st.crtMs; sum.binMs += st.binMs;
			}

			std::vector<double> sorted = times;
			std::sort(sorted.begin(), sorted.end());
			double avg = 0; for (double v : times) avg += v; avg /= times.size();
			const double p99 = sorted[static_cast<size_t>(sorted.size() * 0.99)];
			const double n = static_cast<double>(kFrames);
			const uint32_t threads = jobs.GetThreadCount();
			std::printf("%-28s %7u %8.2f %8.2f %8.0f | %6.2f %6.2f %6.2f %6.2f %6.2f %6.2f\n", c.name, threads, avg, p99, 1000.0 / avg,
				sum.geometryMs / n, sum.shadowMs / n, sum.lightingMs / n, sum.bloomMs / n, sum.compositeMs / n, sum.crtMs / n);
			if (csv) std::fprintf(csv, "%s,%u,%.3f,%.3f,%.1f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f\n", c.name, threads, avg, p99, 1000.0 / avg,
				sum.binMs / n, sum.geometryMs / n, sum.shadowMs / n, sum.lightingMs / n, sum.bloomMs / n, sum.compositeMs / n, sum.crtMs / n);
		}
		if (csv) std::fclose(csv);
		std::printf("sprites per frame: %zu world sprites, %zu lights\n", dl.worldSprites.size(), dl.lights.size());
		return 0;
	}
}

int main(int argc, char** argv)
{
	std::filesystem::path assets = "assets";
	if (!std::filesystem::exists(assets)) assets = std::filesystem::path(argv[0]).parent_path() / "assets";

	const bool bench = argc > 1 && std::string(argv[1]) == "--bench";
	Scene scene;
	if (!BuildScene(scene, assets, bench ? 600 : 400))
	{
		std::fprintf(stderr, "failed to load assets from %s\n", assets.string().c_str());
		return 1;
	}
	if (bench) return RunBenchmark(scene, argc > 2 ? argv[2] : nullptr);

	SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
	WNDCLASSA wc{};
	wc.lpfnWndProc   = WndProc;
	wc.hInstance     = GetModuleHandleA(nullptr);
	wc.lpszClassName = "PixelFoxSandbox";
	wc.hCursor       = LoadCursor(nullptr, IDC_ARROW);
	RegisterClassA(&wc);

	RECT r{ 0, 0, g_nClientW, g_nClientH };
	AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
	HWND hWnd = CreateWindowA(wc.lpszClassName, "PixelFox renderer sandbox", WS_OVERLAPPEDWINDOW | WS_VISIBLE,
		CW_USEDEFAULT, CW_USEDEFAULT, r.right - r.left, r.bottom - r.top, nullptr, nullptr, wc.hInstance, nullptr);

	RECT cr; GetClientRect(hWnd, &cr);
	g_nClientW = cr.right; g_nClientH = cr.bottom;

	auto jobs = std::make_unique<PEJobSystem>();
	auto renderer = std::make_unique<PESoftRenderer>(*jobs, kWidth, kHeight);
	PEPresenter presenter;
	if (!presenter.Init(hWnd, g_nClientW, g_nClientH)) return 1;

	PEDrawList dl;
	PEPostSettings post{};
	bool vsync = true;
	size_t moverCount = 400;
	auto last = std::chrono::steady_clock::now();
	float time = 0.0f, titleTimer = 0.0f;
	double accMs = 0.0; int accFrames = 0;

	while (g_bRunning)
	{
		MSG msg;
		while (PeekMessageA(&msg, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageA(&msg); }
		if (g_bResized) { presenter.Resize(g_nClientW, g_nClientH); g_bResized = false; }

		auto toggle = [](int vk) { const bool k = g_keys[vk]; g_keys[vk] = false; return k; };
		if (toggle(VK_ESCAPE)) g_bRunning = false;
		if (toggle('L')) post.lighting = !post.lighting;
		if (toggle('S')) post.shadows = !post.shadows;
		if (toggle('B')) post.bloomIntensity = post.bloomIntensity > 0.0f ? 0.0f : 0.6f;
		if (toggle('D')) post.dither = !post.dither;
		if (toggle('C')) post.crt = !post.crt;
		if (toggle('A')) simd::SetAVX2Enabled(!simd::IsAVX2Active());
		if (toggle('V')) vsync = !vsync;
		if (toggle(VK_OEM_PLUS))  moverCount = std::min(scene.movers.size(), moverCount + 50);
		if (toggle(VK_OEM_MINUS)) moverCount = moverCount > 50 ? moverCount - 50 : 0;
		for (int k = 0; k <= 9; ++k)
			if (toggle('0' + k))
			{
				renderer.reset();
				jobs = std::make_unique<PEJobSystem>(k == 0 ? -1 : k - 1);
				renderer = std::make_unique<PESoftRenderer>(*jobs, kWidth, kHeight);
			}

		const auto now = std::chrono::steady_clock::now();
		const float dt = std::min(std::chrono::duration<float>(now - last).count(), 0.1f);
		last = now;
		time += dt;

		Simulate(scene, dt);
		float cx, cy; CameraPath(time, cx, cy);
		BuildDrawList(scene, dl, cx, cy, time, moverCount);
		const bool lighting = post.lighting, shadows = post.shadows, dither = post.dither, crt = post.crt;
		const float bloom = post.bloomIntensity;
		dl.post.lighting = lighting; dl.post.shadows = shadows; dl.post.dither = dither; dl.post.crt = crt; dl.post.bloomIntensity = bloom;

		renderer->Render(dl);
		presenter.Present(renderer->Output(), renderer->OutputWidth(), renderer->OutputHeight(), vsync);

		accMs += renderer->Stats().totalMs; ++accFrames;
		titleTimer += dt;
		if (titleTimer >= 0.5f)
		{
			const auto& st = renderer->Stats();
			const std::string title = std::format(
				"PixelFox sandbox | render {:.2f} ms ({} threads, {}) | sprites {}/{} lights {} | geo {:.2f} shd {:.2f} lit {:.2f} blm {:.2f} cmp {:.2f} | {}{}{}{}{}",
				accMs / accFrames, st.threads, simd::IsAVX2Active() ? "AVX2" : "scalar", st.visibleSprites, st.sprites, st.lights,
				st.geometryMs, st.shadowMs, st.lightingMs, st.bloomMs, st.compositeMs,
				lighting ? "L" : "-", shadows ? "S" : "-", bloom > 0 ? "B" : "-", dither ? "D" : "-", crt ? "C" : "-");
			SetWindowTextA(hWnd, title.c_str());
			titleTimer = 0.0f; accMs = 0.0; accFrames = 0;
		}
	}
	return 0;
}
