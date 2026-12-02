// pixelfox by niffoxic mit
#pragma once

#include <Windows.h>

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace pixel_engine
{
	enum class PEPadButton : uint8_t
	{
		A, B, X, Y, LB, RB, LT, RT, Back, Start, LStick, RStick, Up, Down, Left, Right, Count
	};

	enum class PEMouseButton : uint8_t { Left, Right, Middle, Count };

	// one physical input binding
	struct PEBinding
	{
		enum class Kind : uint8_t { None, Key, Mouse, Pad } kind{ Kind::None };
		uint8_t code{ 0 };

		static PEBinding Key(int vk)              { return { Kind::Key,   static_cast<uint8_t>(vk) }; }
		static PEBinding Mouse(PEMouseButton b)   { return { Kind::Mouse, static_cast<uint8_t>(b) }; }
		static PEBinding Pad(PEPadButton b)       { return { Kind::Pad,   static_cast<uint8_t>(b) }; }

		std::string ToString() const;
		static PEBinding FromString(const std::string& s);
		bool operator==(const PEBinding&) const = default;
	};

	// raw state and actions
	class PEInput final
	{
	public:
		static constexpr int kMaxActions = 64;

		PEInput();

		// feed window messages here
		void OnMessage(UINT msg, WPARAM wParam, LPARAM lParam);
		void OnFocusLost();

		// call once per tick
		void BeginTick();

		// raw state
		bool KeyDown    (int vk) const noexcept { return m_keys[vk & 0xFF].down; }
		bool KeyPressed (int vk) const noexcept { return m_keys[vk & 0xFF].pressed; }
		bool KeyReleased(int vk) const noexcept { return m_keys[vk & 0xFF].released; }

		bool MouseDown   (PEMouseButton b) const noexcept { return m_mouse[static_cast<int>(b)].down; }
		bool MousePressed(PEMouseButton b) const noexcept { return m_mouse[static_cast<int>(b)].pressed; }
		int  MouseX() const noexcept { return m_nMouseX; } // client pixels
		int  MouseY() const noexcept { return m_nMouseY; }
		int  WheelDelta() const noexcept { return m_nWheelTick; }
		bool MouseMovedThisTick() const noexcept { return m_bMouseMovedTick; }

		bool  PadConnected() const noexcept { return m_bPadConnected; }
		bool  PadDown   (PEPadButton b) const noexcept { return m_pad[static_cast<int>(b)].down; }
		bool  PadPressed(PEPadButton b) const noexcept { return m_pad[static_cast<int>(b)].pressed; }
		float LeftStickX () const noexcept { return m_fLX; }
		float LeftStickY () const noexcept { return m_fLY; }
		float RightStickX() const noexcept { return m_fRX; }
		float RightStickY() const noexcept { return m_fRY; }
		void  SetRumble(float low, float high, float seconds);

		// last input was gamepad
		bool UsingGamepad() const noexcept { return m_bUsingPad; }

		// named game actions
		void Bind(uint32_t action, const std::string& name, std::initializer_list<PEBinding> bindings);
		void Rebind(uint32_t action, size_t slot, PEBinding binding);
		const std::vector<PEBinding>& Bindings(uint32_t action) const { return m_actions[action].bindings; }
		const std::string& ActionName(uint32_t action) const { return m_actions[action].name; }

		bool ActionDown    (uint32_t action) const noexcept;
		bool ActionPressed (uint32_t action) const noexcept;
		bool ActionReleased(uint32_t action) const noexcept;

		// most recent pressed binding
		PEBinding LastPressed() const noexcept { return m_lastPressed; }

		bool SaveBindings(const std::string& path) const;
		bool LoadBindings(const std::string& path);

	private:
		struct ButtonState
		{
			bool down{ false };
			bool pressed{ false };
			bool released{ false };
			// latched between ticks
			bool latchPressed{ false };
			bool latchReleased{ false };
			bool raw{ false };
		};
		struct Action
		{
			std::string            name;
			std::vector<PEBinding> bindings;
		};

		static void Latch(ButtonState& s, bool down);
		static void Advance(ButtonState& s);
		const ButtonState* StateFor(const PEBinding& b) const noexcept;
		void PollPad();

	private:
		std::array<ButtonState, 256> m_keys{};
		std::array<ButtonState, static_cast<size_t>(PEMouseButton::Count)> m_mouse{};
		std::array<ButtonState, static_cast<size_t>(PEPadButton::Count)>   m_pad{};
		std::array<Action, kMaxActions> m_actions{};

		int  m_nMouseX{ 0 }, m_nMouseY{ 0 };
		int  m_nWheelAccum{ 0 }, m_nWheelTick{ 0 };
		bool m_bMouseMoved{ false }, m_bMouseMovedTick{ false };

		bool  m_bPadConnected{ false };
		bool  m_bUsingPad{ false };
		float m_fLX{ 0 }, m_fLY{ 0 }, m_fRX{ 0 }, m_fRY{ 0 };
		float m_fRumbleTime{ 0.0f };
		uint32_t m_nPadPollCountdown{ 0 };

		PEBinding m_lastPressed{};
	};
} // namespace pixel engine
