// pixelfox by niffoxic mit
#pragma once

#include <string>

namespace pixel_engine
{
	// installs crash log handler
	void InstallCrashHandler(const std::wstring& directory, const std::string& appName, bool showDialog = true);
} // namespace pixel engine
