// pixelfox by niffoxic mit
#include "pch.h"
#include "window.h"

#include <algorithm>

namespace
{
	constexpr char kClassName[] = "PixelFoxWindow";
	constexpr DWORD kWindowedStyle = WS_OVERLAPPEDWINDOW;
}

pixel_engine::PEWindow::~PEWindow()
{
	if (m_hWnd) DestroyWindow(m_hWnd);
	if (m_hInstance) UnregisterClassA(kClassName, m_hInstance);
}

bool pixel_engine::PEWindow::Create(const PEWindowDesc& desc)
{
	SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
	m_hInstance = GetModuleHandleA(nullptr);

	WNDCLASSEXA wc{};
	wc.cbSize        = sizeof(wc);
	wc.style         = CS_HREDRAW | CS_VREDRAW;
	wc.lpfnWndProc   = WndProcSetup;
	wc.hInstance     = m_hInstance;
	wc.hCursor       = LoadCursor(nullptr, IDC_ARROW);
	wc.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
	wc.lpszClassName = kClassName;
	if (desc.iconId)
	{
		wc.hIcon   = LoadIcon(m_hInstance, MAKEINTRESOURCE(desc.iconId));
		wc.hIconSm = wc.hIcon;
	}
	if (!RegisterClassExA(&wc)) return false;

	// fit size to work area
	RECT work{};
	SystemParametersInfoA(SPI_GETWORKAREA, 0, &work, 0);
	RECT r{ 0, 0, desc.clientWidth, desc.clientHeight };
	AdjustWindowRect(&r, kWindowedStyle, FALSE);
	int w = r.right - r.left, h = r.bottom - r.top;
	const int maxW = work.right - work.left, maxH = work.bottom - work.top;
	if (w > maxW || h > maxH)
	{
		const int frameW = w - desc.clientWidth, frameH = h - desc.clientHeight;
		if (desc.snapWidth > 0 && desc.snapHeight > 0)
		{
			const int k = std::max(1, std::min((maxW - frameW) / desc.snapWidth, (maxH - frameH) / desc.snapHeight));
			w = desc.snapWidth * k + frameW;
			h = desc.snapHeight * k + frameH;
		}
		else
		{
			const float s = std::min(static_cast<float>(maxW) / w, static_cast<float>(maxH) / h);
			w = static_cast<int>(w * s); h = static_cast<int>(h * s);
		}
	}

	m_hWnd = CreateWindowExA(0, kClassName, desc.title.c_str(), kWindowedStyle,
		work.left + (maxW - w) / 2, work.top + (maxH - h) / 2, w, h,
		nullptr, nullptr, m_hInstance, this);
	if (!m_hWnd) return false;

	RECT cr{};
	GetClientRect(m_hWnd, &cr);
	m_nClientW = cr.right;
	m_nClientH = cr.bottom;

	ShowWindow(m_hWnd, SW_SHOW);
	if (desc.fullscreen) SetFullscreen(true);
	return true;
}

bool pixel_engine::PEWindow::PumpMessages()
{
	MSG msg{};
	while (PeekMessageA(&msg, nullptr, 0, 0, PM_REMOVE))
	{
		if (msg.message == WM_QUIT) m_bClosed = true;
		TranslateMessage(&msg);
		DispatchMessageA(&msg);
	}
	return !m_bClosed;
}

void pixel_engine::PEWindow::SetTitle(const std::string& title)
{
	SetWindowTextA(m_hWnd, title.c_str());
}

void pixel_engine::PEWindow::SetCursorVisible(bool visible)
{
	if (visible == m_bCursorVisible) return;
	m_bCursorVisible = visible;
	ShowCursor(visible ? TRUE : FALSE);
}

void pixel_engine::PEWindow::SetFullscreen(bool fullscreen)
{
	if (fullscreen == m_bFullscreen || !m_hWnd) return;
	m_bFullscreen = fullscreen;

	if (fullscreen)
	{
		// borderless fullscreen window
		GetWindowPlacement(m_hWnd, &m_placement);
		MONITORINFO mi{ sizeof(mi) };
		GetMonitorInfoA(MonitorFromWindow(m_hWnd, MONITOR_DEFAULTTOPRIMARY), &mi);
		SetWindowLongA(m_hWnd, GWL_STYLE, WS_POPUP | WS_VISIBLE);
		SetWindowPos(m_hWnd, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top,
			mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top,
			SWP_FRAMECHANGED | SWP_NOOWNERZORDER);
	}
	else
	{
		SetWindowLongA(m_hWnd, GWL_STYLE, kWindowedStyle | WS_VISIBLE);
		SetWindowPlacement(m_hWnd, &m_placement);
		SetWindowPos(m_hWnd, nullptr, 0, 0, 0, 0,
			SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
	}
}

LRESULT CALLBACK pixel_engine::PEWindow::WndProcSetup(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
	if (msg == WM_NCCREATE)
	{
		const auto* create = reinterpret_cast<CREATESTRUCTA*>(lParam);
		auto* self = static_cast<PEWindow*>(create->lpCreateParams);
		SetWindowLongPtrA(hWnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
		SetWindowLongPtrA(hWnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&PEWindow::WndProcThunk));
		return self->HandleMessage(hWnd, msg, wParam, lParam);
	}
	return DefWindowProcA(hWnd, msg, wParam, lParam);
}

LRESULT CALLBACK pixel_engine::PEWindow::WndProcThunk(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
	auto* self = reinterpret_cast<PEWindow*>(GetWindowLongPtrA(hWnd, GWLP_USERDATA));
	return self->HandleMessage(hWnd, msg, wParam, lParam);
}

LRESULT pixel_engine::PEWindow::HandleMessage(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
	if (m_hook) m_hook(msg, wParam, lParam);

	switch (msg)
	{
	case WM_CLOSE:
		m_bClosed = true;
		return 0;

	case WM_SIZE:
		// keep size when minimised
		if (LOWORD(lParam) > 0 && HIWORD(lParam) > 0)
		{
			m_nClientW.store(LOWORD(lParam), std::memory_order_relaxed);
			m_nClientH.store(HIWORD(lParam), std::memory_order_relaxed);
			m_nSizeVersion.fetch_add(1u, std::memory_order_release);
		}
		return 0;

	case WM_ACTIVATE:
		m_bFocused = LOWORD(wParam) != WA_INACTIVE;
		return 0;

	case WM_SYSKEYDOWN:
		// alt enter toggles fullscreen
		if (wParam == VK_RETURN && (lParam & (1 << 29)))
		{
			SetFullscreen(!m_bFullscreen);
			return 0;
		}
		break;

	case WM_SYSCHAR:
		return 0; // no beep on alt

	case WM_DPICHANGED:
	{
		const RECT* r = reinterpret_cast<RECT*>(lParam);
		SetWindowPos(hWnd, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
		return 0;
	}

	default:
		break;
	}
	return DefWindowProcA(hWnd, msg, wParam, lParam);
}
