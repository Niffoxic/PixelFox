#include <gtest/gtest.h>

#include <atomic>
#include <vector>

#include "pixel_engine/jobs/job_system.h"

using pixel_engine::PEJobSystem;

TEST(JobSystem, EveryIndexRunsExactlyOnce)
{
	for (int workers : { 0, 1, 3, 7, 15 })
	{
		PEJobSystem jobs(workers);
		for (uint32_t count : { 1u, 2u, 17u, 90u, 1000u })
		{
			std::vector<std::atomic<int>> hits(count);
			jobs.ParallelFor(count, [&](uint32_t i, uint32_t) { hits[i].fetch_add(1); });
			for (uint32_t i = 0; i < count; ++i)
				ASSERT_EQ(hits[i].load(), 1) << "workers=" << workers << " count=" << count << " index=" << i;
		}
	}
}

TEST(JobSystem, ZeroCountIsANoOp)
{
	PEJobSystem jobs(4);
	bool ran = false;
	jobs.ParallelFor(0u, [&](uint32_t, uint32_t) { ran = true; });
	EXPECT_FALSE(ran);
}

TEST(JobSystem, WorkerIndicesAreInRange)
{
	PEJobSystem jobs(5);
	std::atomic<bool> bad{ false };
	jobs.ParallelFor(500u, [&](uint32_t, uint32_t w) { if (w >= jobs.GetThreadCount()) bad = true; });
	EXPECT_FALSE(bad.load());
}

TEST(JobSystem, ManyBackToBackDispatches)
{
	// many dispatches no deadlock
	PEJobSystem jobs(7);
	std::atomic<uint64_t> total{ 0 };
	for (int frame = 0; frame < 3000; ++frame)
		jobs.ParallelFor(32u, [&](uint32_t i, uint32_t) { total.fetch_add(i + 1); });
	EXPECT_EQ(total.load(), 3000ull * (32ull * 33ull / 2ull));
}
