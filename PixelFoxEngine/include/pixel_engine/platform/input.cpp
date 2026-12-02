// pixelfox by niffoxic mit
#include "pch.h"
#include "input.h"

#include <Xinput.h>
#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>

#pragma comment(lib, "Xinput.lib")

namespace
{
	constexpr float kFixedTick = 1.0f / 60.0f;

	constexpr const char* kPadNames[] =
	{
		"A", "B", "X", "Y", "LB", "RB", "LT", "RT", "Back", "Start", "LStick", "RStick", "Up", "Down", "Left", "Right"
	};
	constexpr const char* kMouseNames[] = { "MouseLeft", "MouseRight", "MouseMiddle" };

	// radial rescaled deadzone
	void ApplyDeadzone(SHORT rx, SHORT ry, SHORT deadzone, float& outX, float& outY)
	{
		const float x = rx / 32767.0f, y = ry / 32767.0f;
		const float mag = std::sqrt(x * x + y * y);
		const float dz = deadzone / 32767.0f;
		if (mag < dz) { outX = outY = 0.0f; return; }
		const float scaled = std::min((mag - dz) / (1.0f - dz), 1.0f);
		outX = x / mag * scaled;
		outY = -y / mag * scaled; // screen y is down
	}
}

std::string pixel_engine::PEBinding::ToString() const
{
	switch (kind)
	{
	case Kind::Key:   return "Key:" + std::to_string(code);
	case Kind::Mouse: return code < 3 ? kMouseNames[code] : "None";
	case Kind::Pad:   return std::string("Pad:") + (code < static_cast<uint8_t>(PEPadButton::Count) ? kPadNames[code] : "?");
	default:          return "None";
	}
}

pixel_engine::PEBinding pixel_engine::PEBinding::FromString(const std::string& s)
{
	if (s.rfind("Key:", 0) == 0)
	{
		const int vk = std::atoi(s.c_str() + 4);
		return (vk > 0 && vk < 256) ? Key(vk) : PEBinding{};
	}
	for (uint8_t i = 0; i < 3; ++i)
		if (s == kMouseNames[i]) return Mouse(static_cast<PEMouseButton>(i));
	if (s.rfind("Pad:", 0) == 0)
		for (uint8_t i = 0; i < static_cast<uint8_t>(PEPadButton::Count); ++i)
			if (s.substr(4) == kPadNames[i]) return Pad(static_cast<PEPadButton>(i));
	return {};
}

pixel_engine::PEInput::PEInput() = default;

void pixel_engine::PEInput::Latch(ButtonState& s, bool down)
{
	if (down && !s.raw) s.latchPressed = true;
	if (!down && s.raw) s.latchReleased = true;
	s.raw = down;
}

void pixel_engine::PEInput::Advance(ButtonState& s)
{
	s.pressed  = s.latchPressed;
	s.released = s.latchReleased;
	// short taps still count
	s.down = s.raw || s.latchPressed;
	s.latchPressed = s.latchReleased = false;
}

void pixel_engine::PEInput::OnMessage(UINT msg, WPARAM wParam, LPARAM lParam)
{
	switch (msg)
	{
	case WM_KEYDOWN:
	case WM_SYSKEYDOWN:
	{
		const int vk = static_cast<int>(wParam & 0xFF);
		if (!m_keys[vk].raw) m_lastPressed = PEBinding::Key(vk);
		Latch(m_keys[vk], true);
		m_bUsingPad = false;
		break;
	}
	case WM_KEYUP:
	case WM_SYSKEYUP:
		Latch(m_keys[wParam & 0xFF], false);
		break;

	case WM_LBUTTONDOWN: case WM_LBUTTONUP:
	case WM_RBUTTONDOWN: case WM_RBUTTONUP:
	case WM_MBUTTONDOWN: case WM_MBUTTONUP:
	{
		const bool down = msg == WM_LBUTTONDOWN || msg == WM_RBUTTONDOWN || msg == WM_MBUTTONDOWN;
		const PEMouseButton b = (msg == WM_LBUTTONDOWN || msg == WM_LBUTTONUP) ? PEMouseButton::Left
			: (msg == WM_RBUTTONDOWN || msg == WM_RBUTTONUP) ? PEMouseButton::Right : PEMouseButton::Middle;
		ButtonState& s = m_mouse[static_cast<int>(b)];
		if (down && !s.raw) m_lastPressed = PEBinding::Mouse(b);
		Latch(s, down);
		m_bUsingPad = false;
		break;
	}
	case WM_MOUSEMOVE:
		m_nMouseX = GET_X_LPARAM(lParam);
		m_nMouseY = GET_Y_LPARAM(lParam);
		m_bMouseMoved = true;
		m_bUsingPad = false;
		break;

	case WM_MOUSEWHEEL:
		m_nWheelAccum += GET_WHEEL_DELTA_WPARAM(wParam) / WHEEL_DELTA;
		break;

	case WM_KILLFOCUS:
		OnFocusLost();
		break;

	default:
		break;
	}
}

void pixel_engine::PEInput::OnFocusLost()
{
	// release keys on focus loss
	for (auto& k : m_keys)  Latch(k, false);
	for (auto& m : m_mouse) Latch(m, false);
	SetRumble(0, 0, 0);
}

void pixel_engine::PEInput::PollPad()
{
	// retry missing pad slowly
	if (!m_bPadConnected && m_nPadPollCountdown > 0) { --m_nPadPollCountdown; return; }

	XINPUT_STATE state{};
	if (XInputGetState(0, &state) != ERROR_SUCCESS)
	{
		m_bPadConnected = false;
		m_nPadPollCountdown = 60;
		for (auto& b : m_pad) Latch(b, false);
		m_fLX = m_fLY = m_fRX = m_fRY = 0.0f;
		return;
	}
	m_bPadConnected = true;

	const XINPUT_GAMEPAD& g = state.Gamepad;
	const WORD buttons[] =
	{
		XINPUT_GAMEPAD_A, XINPUT_GAMEPAD_B, XINPUT_GAMEPAD_X, XINPUT_GAMEPAD_Y,
		XINPUT_GAMEPAD_LEFT_SHOULDER, XINPUT_GAMEPAD_RIGHT_SHOULDER, 0, 0,
		XINPUT_GAMEPAD_BACK, XINPUT_GAMEPAD_START, XINPUT_GAMEPAD_LEFT_THUMB, XINPUT_GAMEPAD_RIGHT_THUMB,
		XINPUT_GAMEPAD_DPAD_UP, XINPUT_GAMEPAD_DPAD_DOWN, XINPUT_GAMEPAD_DPAD_LEFT, XINPUT_GAMEPAD_DPAD_RIGHT,
	};

	bool any = false;
	for (int i = 0; i < static_cast<int>(PEPadButton::Count); ++i)
	{
		bool down = false;
		if (i == static_cast<int>(PEPadButton::LT))      down = g.bLeftTrigger  > XINPUT_GAMEPAD_TRIGGER_THRESHOLD;
		else if (i == static_cast<int>(PEPadButton::RT)) down = g.bRightTrigger > XINPUT_GAMEPAD_TRIGGER_THRESHOLD;
		else                                              down = (g.wButtons & buttons[i]) != 0;

		ButtonState& s = m_pad[i];
		if (down && !s.raw) m_lastPressed = PEBinding::Pad(static_cast<PEPadButton>(i));
		any |= down;
		Latch(s, down);
	}

	ApplyDeadzone(g.sThumbLX, g.sThumbLY, XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE, m_fLX, m_fLY);
	ApplyDeadzone(g.sThumbRX, g.sThumbRY, XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE, m_fRX, m_fRY);
	if (any || m_fLX != 0 || m_fLY != 0 || m_fRX != 0 || m_fRY != 0) m_bUsingPad = true;

	if (m_fRumbleTime > 0.0f)
	{
		m_fRumbleTime -= kFixedTick;
		if (m_fRumbleTime <= 0.0f) SetRumble(0, 0, 0);
	}
}

void pixel_engine::PEInput::SetRumble(float low, float high, float seconds)
{
	if (!m_bPadConnected) return;
	XINPUT_VIBRATION v{};
	v.wLeftMotorSpeed  = static_cast<WORD>(std::clamp(low,  0.0f, 1.0f) * 65535.0f);
	v.wRightMotorSpeed = static_cast<WORD>(std::clamp(high, 0.0f, 1.0f) * 65535.0f);
	XInputSetState(0, &v);
	m_fRumbleTime = seconds;
}

void pixel_engine::PEInput::BeginTick()
{
	PollPad();
	for (auto& k : m_keys)  Advance(k);
	for (auto& m : m_mouse) Advance(m);
	for (auto& p : m_pad)   Advance(p);
	m_nWheelTick = m_nWheelAccum;
	m_nWheelAccum = 0;
	m_bMouseMovedTick = m_bMouseMoved;
	m_bMouseMoved = false;
}

void pixel_engine::PEInput::Bind(uint32_t action, const std::string& name, std::initializer_list<PEBinding> bindings)
{
	if (action >= kMaxActions) return;
	m_actions[action].name = name;
	m_actions[action].bindings.assign(bindings.begin(), bindings.end());
}

void pixel_engine::PEInput::Rebind(uint32_t action, size_t slot, PEBinding binding)
{
	if (action >= kMaxActions) return;
	auto& b = m_actions[action].bindings;
	if (slot >= b.size()) b.resize(slot + 1);
	b[slot] = binding;
}

const pixel_engine::PEInput::ButtonState* pixel_engine::PEInput::StateFor(const PEBinding& b) const noexcept
{
	switch (b.kind)
	{
	case PEBinding::Kind::Key:   return &m_keys[b.code];
	case PEBinding::Kind::Mouse: return b.code < m_mouse.size() ? &m_mouse[b.code] : nullptr;
	case PEBinding::Kind::Pad:   return b.code < m_pad.size() ? &m_pad[b.code] : nullptr;
	default:                     return nullptr;
	}
}

bool pixel_engine::PEInput::ActionDown(uint32_t action) const noexcept
{
	if (action >= kMaxActions) return false;
	for (const auto& b : m_actions[action].bindings)
		if (const auto* s = StateFor(b); s && s->down) return true;
	return false;
}

bool pixel_engine::PEInput::ActionPressed(uint32_t action) const noexcept
{
	if (action >= kMaxActions) return false;
	for (const auto& b : m_actions[action].bindings)
		if (const auto* s = StateFor(b); s && s->pressed) return true;
	return false;
}

bool pixel_engine::PEInput::ActionReleased(uint32_t action) const noexcept
{
	if (action >= kMaxActions) return false;
	for (const auto& b : m_actions[action].bindings)
		if (const auto* s = StateFor(b); s && s->released) return true;
	return false;
}

bool pixel_engine::PEInput::SaveBindings(const std::string& path) const
{
	std::ofstream out(path, std::ios::trunc);
	if (!out) return false;
	out << "# action = binding, binding, ...\n";
	for (const auto& a : m_actions)
	{
		if (a.name.empty()) continue;
		out << a.name << " =";
		for (size_t i = 0; i < a.bindings.size(); ++i)
			out << (i ? ", " : " ") << a.bindings[i].ToString();
		out << '\n';
	}
	return static_cast<bool>(out);
}

bool pixel_engine::PEInput::LoadBindings(const std::string& path)
{
	std::ifstream in(path);
	if (!in) return false;

	std::string line;
	while (std::getline(in, line))
	{
		if (line.empty() || line[0] == '#') continue;
		const auto eq = line.find('=');
		if (eq == std::string::npos) continue;

		auto trim = [](std::string s)
		{
			s.erase(0, s.find_first_not_of(" \t\r"));
			s.erase(s.find_last_not_of(" \t\r") + 1);
			return s;
		};
		const std::string name = trim(line.substr(0, eq));

		// ignore unknown action names
		for (auto& a : m_actions)
		{
			if (a.name != name) continue;
			std::vector<PEBinding> parsed;
			std::stringstream ss(line.substr(eq + 1));
			std::string item;
			while (std::getline(ss, item, ','))
				if (const PEBinding b = PEBinding::FromString(trim(item)); b.kind != PEBinding::Kind::None)
					parsed.push_back(b);
			if (!parsed.empty()) a.bindings = std::move(parsed);
		}
	}
	return true;
}
