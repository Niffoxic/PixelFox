// vulpes noctis mit license
#include "event_log.h"

#include <chrono>
#include <cstdio>
#include <mutex>

namespace
{
	std::mutex g_mutex;
	FILE*      g_file{ nullptr };
	const auto g_start = std::chrono::steady_clock::now();
}

void vn::StartSessionLog(const std::string& path)
{
	std::lock_guard lock(g_mutex);
	if (g_file) std::fclose(g_file);
	g_file = std::fopen(path.c_str(), "w");
}

void vn::WriteEventLog(const std::string& line)
{
	std::lock_guard lock(g_mutex);
	if (!g_file) return;
	const double t = std::chrono::duration<double>(std::chrono::steady_clock::now() - g_start).count();
	std::fprintf(g_file, "[%9.3f] %s\n", t, line.c_str());
	std::fflush(g_file); // survive a crash
}
