// vulpes noctis mit license
#include <Windows.h>
#include <ShlObj.h>

#include <exception>
#include <string>

#include "game.h"
#include "pixel_engine/platform/crash_handler.h"
#include "resource.h"

int WINAPI WinMain(_In_ HINSTANCE, _In_opt_ HINSTANCE, _In_ LPSTR, _In_ int)
{
	// crash reports location
	PWSTR appData = nullptr;
	if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &appData)))
	{
		const std::wstring dir = std::wstring(appData) + L"\\VulpesNoctis";
		CreateDirectoryW(dir.c_str(), nullptr);
		pixel_engine::InstallCrashHandler(dir, "Vulpes Noctis");
		CoTaskMemFree(appData);
	}

	try
	{
		pixel_engine::PEEngineDesc desc{};
		desc.window.title        = "Vulpes Noctis";
		desc.window.clientWidth  = 1920;
		desc.window.clientHeight = 1080;
		desc.window.iconId       = IDI_ICON1;
		desc.window.snapWidth    = 480;
		desc.window.snapHeight   = 270;
		// four times scale at 1080p
		desc.renderWidth  = 480;
		desc.renderHeight = 270;
		desc.tickRate     = 60.0f;

		vn::Game game;
		pixel_engine::PEEngine engine;
		return engine.Run(game, desc);
	}
	catch (const std::exception& ex)
	{
		MessageBoxA(nullptr, ex.what(), "Vulpes Noctis crashed", MB_ICONERROR | MB_OK);
	}
	catch (...)
	{
		MessageBoxA(nullptr, "Unknown fatal error.", "Vulpes Noctis crashed", MB_ICONERROR | MB_OK);
	}
	return 1;
}
