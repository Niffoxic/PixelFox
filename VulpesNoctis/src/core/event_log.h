// vulpes noctis mit license
#pragma once

#include <format>
#include <string>

namespace vn
{
	// small gameplay session log
	void StartSessionLog(const std::string& path);
	void WriteEventLog(const std::string& line);

	template<class... Args>
	void EventLog(std::format_string<Args...> fmt, Args&&... args)
	{
		WriteEventLog(std::format(fmt, std::forward<Args>(args)...));
	}
} // namespace vn
