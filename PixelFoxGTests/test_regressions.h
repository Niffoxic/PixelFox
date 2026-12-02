#pragma once
#include "pch.h"
#include "core/vector.h"
#include "core/unordered_map.h"

#include <string>

// code audit regression tests

TEST(FoxVectorRegression, ReserveKeepsElements)
{
    fox::vector<int> v;
    v.push_back(1); v.push_back(2); v.push_back(3);
    v.reserve(100);
    ASSERT_EQ(v.size(), 3u);
    EXPECT_EQ(v[0], 1); EXPECT_EQ(v[1], 2); EXPECT_EQ(v[2], 3);
    EXPECT_GE(v.capacity(), 100u);
}

TEST(FoxVectorRegression, ResizeGrowKeepsPrefixAndValueInitialises)
{
    fox::vector<int> v;
    v.push_back(7); v.push_back(8);
    v.resize(5);
    ASSERT_EQ(v.size(), 5u);
    EXPECT_EQ(v[0], 7); EXPECT_EQ(v[1], 8);
    EXPECT_EQ(v[2], 0); EXPECT_EQ(v[4], 0);
}

TEST(FoxVectorRegression, ResizeShrinkThenPushBack)
{
    fox::vector<std::string> v;
    v.push_back("a"); v.push_back("b"); v.push_back("c");
    v.resize(0);
    EXPECT_EQ(v.size(), 0u);
    v.push_back("d"); // null pointer write bug
    ASSERT_EQ(v.size(), 1u);
    EXPECT_EQ(v[0], "d");
}

TEST(FoxVectorRegression, ResizeWithValueOnlyFillsNewSlots)
{
    fox::vector<std::string> v;
    v.push_back("keep");
    v.resize(3, std::string("new"));
    ASSERT_EQ(v.size(), 3u);
    EXPECT_EQ(v[0], "keep"); EXPECT_EQ(v[1], "new"); EXPECT_EQ(v[2], "new");
    v.resize(1, std::string("x"));
    ASSERT_EQ(v.size(), 1u);
    EXPECT_EQ(v[0], "keep");
}

TEST(FoxVectorRegression, ShrinkToFitKeepsElements)
{
    fox::vector<std::string> v;
    for (int i = 0; i < 50; ++i) v.push_back(std::to_string(i));
    v.reserve(4096);
    v.shrink_to_fit();
    EXPECT_EQ(v.capacity(), 50u);
    EXPECT_EQ(v[49], "49");
    v.clear();
    v.shrink_to_fit();
    EXPECT_EQ(v.capacity(), 0u);
}

TEST(FoxVectorRegression, AtIsConstCorrect)
{
    fox::vector<int> v;
    v.push_back(5);
    v.at(0) = 6; // mutable at reference
    const auto& cv = v;
    static_assert(std::is_const_v<std::remove_reference_t<decltype(cv.at(0))>>);
    EXPECT_EQ(cv.at(0), 6);
    EXPECT_THROW((void)cv.at(1), std::out_of_range);
}

TEST(FoxVectorRegression, InsertElementOfItselfWhileGrowing)
{
    fox::vector<std::string> v;
    v.push_back("first"); v.push_back("second");
    v.shrink_to_fit(); // full so insert reallocates
    auto it = v.insert(v.begin(), v[1]); // reference into vector
    (void)it;
    ASSERT_EQ(v.size(), 3u);
    EXPECT_EQ(v[0], "second"); EXPECT_EQ(v[1], "first"); EXPECT_EQ(v[2], "second");
}

TEST(FoxVectorRegression, InsertRangeFromAnotherVector)
{
    fox::vector<int> a, b;
    a.push_back(1); a.push_back(2);
    b.push_back(10); b.push_back(20); b.push_back(30);
    (void)a.insert(a.end(), b.begin(), b.end());
    ASSERT_EQ(a.size(), 5u);
    EXPECT_EQ(a[2], 10); EXPECT_EQ(a[4], 30);
}

TEST(FoxVectorRegression, InsertRangeFromItself)
{
    fox::vector<int> a;
    a.push_back(1); a.push_back(2); a.push_back(3);
    (void)a.insert(a.begin() + 1, a.begin(), a.end());
    ASSERT_EQ(a.size(), 6u);
    const int expect[6] = { 1, 1, 2, 3, 2, 3 };
    for (int i = 0; i < 6; ++i) EXPECT_EQ(a[i], expect[i]);
}

TEST(FoxMapRegression, LookupsOnMovedFromMapAreSafe)
{
    fox::unordered_map<int, int> a;
    (void)a.insert_or_assign(1, 10);
    fox::unordered_map<int, int> b(std::move(a));
    EXPECT_EQ(a.find(1), nullptr); // null bucket array bug
    EXPECT_FALSE(a.contains(1));
    EXPECT_FALSE(a.erase(1));
    ASSERT_NE(b.find(1), nullptr);
    EXPECT_EQ(*b.find(1), 10);
}

TEST(FoxMapRegression, TryEmplaceRunsTheConstructor)
{
    fox::unordered_map<int, std::string> m;
    auto& s = m.try_emplace_get(3, 5, 'x'); // string of five x
    EXPECT_EQ(s, "xxxxx");
    m.clear(); // must match node creation
    EXPECT_TRUE(m.empty());
}
