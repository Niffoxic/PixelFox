#include <gtest/gtest.h>

#include <cstdio>
#include <filesystem>

#include "pixel_engine/platform/input.h"

using namespace pixel_engine;

namespace
{
	void Key(PEInput& in, int vk, bool down) { in.OnMessage(down ? WM_KEYDOWN : WM_KEYUP, vk, down ? 0 : (3 << 30)); }
}

TEST(Input, PressIsSeenByExactlyOneTick)
{
	PEInput in;
	Key(in, 'A', true);
	in.BeginTick();
	EXPECT_TRUE(in.KeyPressed('A'));
	EXPECT_TRUE(in.KeyDown('A'));
	in.BeginTick();
	EXPECT_FALSE(in.KeyPressed('A'));
	EXPECT_TRUE(in.KeyDown('A'));
}

TEST(Input, TapShorterThanATickIsNotLost)
{
	PEInput in;
	Key(in, VK_SPACE, true);
	Key(in, VK_SPACE, false);
	in.BeginTick();
	EXPECT_TRUE(in.KeyPressed(VK_SPACE));
	EXPECT_TRUE(in.KeyReleased(VK_SPACE));
	in.BeginTick();
	EXPECT_FALSE(in.KeyDown(VK_SPACE));
}

TEST(Input, KeyUpReportsReleaseNotPress)
{
	// keyup double toggle bug
	PEInput in;
	Key(in, 'F', true);
	in.BeginTick();
	Key(in, 'F', false);
	in.BeginTick();
	EXPECT_FALSE(in.KeyPressed('F'));
	EXPECT_TRUE(in.KeyReleased('F'));
}

TEST(Input, AutoRepeatDoesNotRepress)
{
	PEInput in;
	Key(in, 'W', true);
	in.BeginTick();
	Key(in, 'W', true); // windows auto repeat
	in.BeginTick();
	EXPECT_FALSE(in.KeyPressed('W'));
}

TEST(Input, FocusLossReleasesKeys)
{
	PEInput in;
	Key(in, 'D', true);
	in.BeginTick();
	in.OnFocusLost();
	in.BeginTick();
	EXPECT_FALSE(in.KeyDown('D'));
}

TEST(Input, ActionsUseAnyBinding)
{
	PEInput in;
	in.Bind(0, "attack", { PEBinding::Key('J'), PEBinding::Mouse(PEMouseButton::Left) });
	in.OnMessage(WM_LBUTTONDOWN, 0, 0);
	in.BeginTick();
	EXPECT_TRUE(in.ActionPressed(0));
	in.OnMessage(WM_LBUTTONUP, 0, 0);
	Key(in, 'J', true);
	in.BeginTick();
	EXPECT_TRUE(in.ActionPressed(0));
	EXPECT_TRUE(in.ActionDown(0));
}

TEST(Input, BindingsRoundTripThroughFile)
{
	const auto path = (std::filesystem::temp_directory_path() / "vn_bindings_test.ini").string();
	PEInput a;
	a.Bind(3, "dash", { PEBinding::Key(VK_SPACE), PEBinding::Pad(PEPadButton::A) });
	a.Rebind(3, 0, PEBinding::Key('Q'));
	ASSERT_TRUE(a.SaveBindings(path));

	PEInput b;
	b.Bind(3, "dash", { PEBinding::Key(VK_SPACE) });
	ASSERT_TRUE(b.LoadBindings(path));
	ASSERT_EQ(b.Bindings(3).size(), 2u);
	EXPECT_EQ(b.Bindings(3)[0], PEBinding::Key('Q'));
	EXPECT_EQ(b.Bindings(3)[1], PEBinding::Pad(PEPadButton::A));
	std::remove(path.c_str());
}
