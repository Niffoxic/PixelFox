// pixelfox by niffoxic mit
#include "pch.h"
#include "crash_handler.h"

#include <DbgHelp.h>

#include <atomic>
#include <csignal>
#include <cstdio>
#include <exception>

#pragma comment(lib, "Dbghelp.lib")

namespace
{
	std::wstring       g_dir;
	std::string        g_app;
	std::atomic<bool>  g_handling{ false };
	bool               g_dialog{ true };

	void WriteStack(FILE* f, CONTEXT ctx)
	{
		HANDLE process = GetCurrentProcess();
		HANDLE thread  = GetCurrentThread();
		SymSetOptions(SYMOPT_LOAD_LINES | SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS);
		SymInitialize(process, nullptr, TRUE);

		STACKFRAME64 frame{};
		frame.AddrPC.Offset    = ctx.Rip; frame.AddrPC.Mode    = AddrModeFlat;
		frame.AddrFrame.Offset = ctx.Rbp; frame.AddrFrame.Mode = AddrModeFlat;
		frame.AddrStack.Offset = ctx.Rsp; frame.AddrStack.Mode = AddrModeFlat;

		alignas(SYMBOL_INFO) char symbolBuffer[sizeof(SYMBOL_INFO) + 512]{};
		auto* symbol = reinterpret_cast<SYMBOL_INFO*>(symbolBuffer);
		symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
		symbol->MaxNameLen   = 511;

		for (int i = 0; i < 48; ++i)
		{
			if (!StackWalk64(IMAGE_FILE_MACHINE_AMD64, process, thread, &frame, &ctx, nullptr,
				SymFunctionTableAccess64, SymGetModuleBase64, nullptr) || frame.AddrPC.Offset == 0)
				break;

			const DWORD64 addr = frame.AddrPC.Offset;
			DWORD64 disp = 0;
			const char* name = SymFromAddr(process, addr, &disp, symbol) ? symbol->Name : "?";

			IMAGEHLP_LINE64 line{ sizeof(IMAGEHLP_LINE64) };
			DWORD lineDisp = 0;
			if (SymGetLineFromAddr64(process, addr, &lineDisp, &line))
				std::fprintf(f, "  #%02d %s  (%s:%lu)\n", i, name, line.FileName, line.LineNumber);
			else
				std::fprintf(f, "  #%02d %s  [0x%llx]\n", i, name, static_cast<unsigned long long>(addr));
		}
		SymCleanup(process);
	}

	void Report(EXCEPTION_POINTERS* info, const char* reason)
	{
		if (g_handling.exchange(true)) return; // crashed while reporting

		const std::wstring logPath = g_dir + L"\\crash.log";
		const std::wstring dmpPath = g_dir + L"\\crash.dmp";

		FILE* f = nullptr;
		if (_wfopen_s(&f, logPath.c_str(), L"w") == 0 && f)
		{
			std::fprintf(f, "%s crashed: %s\n", g_app.c_str(), reason);
			if (info)
			{
				std::fprintf(f, "exception 0x%08lX at 0x%p\n", info->ExceptionRecord->ExceptionCode, info->ExceptionRecord->ExceptionAddress);
				if (info->ExceptionRecord->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && info->ExceptionRecord->NumberParameters >= 2)
					std::fprintf(f, "%s address 0x%llx\n", info->ExceptionRecord->ExceptionInformation[0] ? "writing" : "reading",
						static_cast<unsigned long long>(info->ExceptionRecord->ExceptionInformation[1]));
				std::fprintf(f, "\nstack:\n");
				WriteStack(f, *info->ContextRecord);
			}
			else
			{
				CONTEXT ctx{};
				RtlCaptureContext(&ctx);
				std::fprintf(f, "\nstack:\n");
				WriteStack(f, ctx);
			}
			std::fclose(f);
		}

		HANDLE dump = CreateFileW(dmpPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
		if (dump != INVALID_HANDLE_VALUE)
		{
			MINIDUMP_EXCEPTION_INFORMATION mei{ GetCurrentThreadId(), info, FALSE };
			MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), dump,
				static_cast<MINIDUMP_TYPE>(MiniDumpWithThreadInfo | MiniDumpWithIndirectlyReferencedMemory),
				info ? &mei : nullptr, nullptr, nullptr);
			CloseHandle(dump);
		}

		const std::wstring msg = L"Sorry, the game crashed.\n\nA report was saved to:\n" + logPath;
		if (g_dialog) MessageBoxW(nullptr, msg.c_str(), L"Crash", MB_ICONERROR | MB_OK);
	}

	LONG WINAPI OnUnhandled(EXCEPTION_POINTERS* info)
	{
		Report(info, "unhandled exception");
		return EXCEPTION_EXECUTE_HANDLER;
	}

	void OnAbort(int) { Report(nullptr, "abort()"); TerminateProcess(GetCurrentProcess(), 3); }
	void OnTerminate() { Report(nullptr, "std::terminate"); TerminateProcess(GetCurrentProcess(), 3); }
}

void pixel_engine::InstallCrashHandler(const std::wstring& directory, const std::string& appName, bool showDialog)
{
	g_dialog = showDialog;
	g_dir = directory;
	g_app = appName;
	SetUnhandledExceptionFilter(OnUnhandled);
	std::signal(SIGABRT, OnAbort);
	std::set_terminate(OnTerminate);
	_set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
}
