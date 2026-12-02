// pixelfox by niffoxic mit
#pragma once

#include <Windows.h>

#include <atomic>
#include <functional>
#include <string>

namespace pixel_engine
{
	struct PEWindowDesc
	{
		std::string title{ "PixelFox" };
		int         clientWidth{ 1920 };
		int         clientHeight{ 1080 };
		int         iconId{ 0 };
		bool        fullscreen{ false };
		// integer scale step size
		int         snapWidth{ 0 };
		int         snapHeight{ 0 };
	};

	// win32 main thread window
	class PEWindow final
	{
	public:
		using MessageHook = std::function<void(UINT msg, WPARAM wParam, LPARAM lParam)>;

		PEWindow() = default;
		~PEWindow();

		PEWindow(const PEWindow&)            = delete;
		PEWindow& operator=(const PEWindow&) = delete;

		bool Create(const PEWindowDesc& desc);

		// false once closed
		bool PumpMessages();

		void SetMessageHook(MessageHook hook) { m_hook = std::move(hook); }
		void SetTitle(const std::string& title);
		void SetFullscreen(bool fullscreen);
		bool IsFullscreen() const noexcept { return m_bFullscreen; }
		bool HasFocus() const noexcept { return m_bFocused; }
		void SetCursorVisible(bool visible);

		HWND Handle() const noexcept { return m_hWnd; }
		int  ClientWidth () const noexcept { return m_nClientW.load(std::memory_order_relaxed); }
		int  ClientHeight() const noexcept { return m_nClientH.load(std::memory_order_relaxed); }

		// bumped on size change
		uint32_t SizeVersion() const noexcept { return m_nSizeVersion.load(std::memory_order_acquire); }

	private:
		static LRESULT CALLBACK WndProcSetup(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);
		static LRESULT CALLBACK WndProcThunk(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);
		LRESULT HandleMessage(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

	private:
		HWND            m_hWnd{ nullptr };
		HINSTANCE       m_hInstance{ nullptr };
		MessageHook     m_hook;
		WINDOWPLACEMENT m_placement{ sizeof(WINDOWPLACEMENT) };
		bool            m_bFullscreen{ false };
		bool            m_bFocused{ true };
		bool            m_bClosed{ false };
		bool            m_bCursorVisible{ true };

		std::atomic<int>      m_nClientW{ 0 };
		std::atomic<int>      m_nClientH{ 0 };
		std::atomic<uint32_t> m_nSizeVersion{ 0 };
	};
} // namespace pixel engine
