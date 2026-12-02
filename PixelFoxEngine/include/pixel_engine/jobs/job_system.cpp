// pixelfox by niffoxic mit
#include "pch.h"
#include "job_system.h"

#include <immintrin.h>

#include <algorithm>
#include <chrono>
#include <string>
#include <vector>

namespace
{
	// spin before sleeping
	constexpr auto kSpinTime = std::chrono::microseconds(300);

	uint32_t CountPhysicalCores()
	{
		DWORD bytes = 0;
		GetLogicalProcessorInformationEx(RelationProcessorCore, nullptr, &bytes);
		std::vector<uint8_t> buffer(bytes);
		auto* info = reinterpret_cast<SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX*>(buffer.data());
		if (!GetLogicalProcessorInformationEx(RelationProcessorCore, info, &bytes))
			return std::max(1u, std::thread::hardware_concurrency() / 2u);

		uint32_t cores = 0;
		for (DWORD offset = 0; offset < bytes; ++cores)
			offset += reinterpret_cast<SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX*>(buffer.data() + offset)->Size;
		return std::max(1u, cores);
	}
}

pixel_engine::PEJobSystem::PEJobSystem(int requested)
{
	uint32_t workerCount = static_cast<uint32_t>(std::max(requested, 0));
	if (requested < 0)
	{
		// one worker per core
		workerCount = std::max(1u, CountPhysicalCores()) - 1u;
	}

	m_workers.reserve(workerCount);
	for (uint32_t i = 0; i < workerCount; ++i)
	{
		m_workers.emplace_back([this, i] { WorkerLoop(i + 1u); });

		const std::wstring name = L"PE Worker " + std::to_wstring(i + 1u);
		SetThreadDescription(m_workers.back().native_handle(), name.c_str());
	}
}

pixel_engine::PEJobSystem::~PEJobSystem()
{
	{
		std::lock_guard lock(m_mutex);
		m_bStop.store(true, std::memory_order_release);
	}
	m_wake.notify_all();
	for (auto& t : m_workers) t.join();
}

void pixel_engine::PEJobSystem::ParallelFor(uint32_t count, const Task& task)
{
	if (count == 0u) return;

	if (count == 1u || m_workers.empty())
	{
		for (uint32_t i = 0; i < count; ++i) task(i, 0u);
		return;
	}

	m_pTask  = &task;
	m_nCount = count;
	m_nNext.store(0u, std::memory_order_relaxed);
	m_nRemaining.store(count, std::memory_order_relaxed);
	m_nActiveWorkers.store(static_cast<uint32_t>(m_workers.size()), std::memory_order_relaxed);
	{
		// publish under the lock
		std::lock_guard lock(m_mutex);
		m_nGeneration.fetch_add(1u, std::memory_order_release);
	}
	m_wake.notify_all();

	RunItems(0u);

	// wait for batch completion
	while (m_nActiveWorkers.load(std::memory_order_acquire) != 0u)
		_mm_pause();
	m_pTask = nullptr;
}

void pixel_engine::PEJobSystem::RunItems(uint32_t workerIndex)
{
	const Task& task = *m_pTask;
	const uint32_t count = m_nCount;
	while (true)
	{
		const uint32_t i = m_nNext.fetch_add(1u, std::memory_order_relaxed);
		if (i >= count) break;
		task(i, workerIndex);
		m_nRemaining.fetch_sub(1u, std::memory_order_acq_rel);
	}
}

void pixel_engine::PEJobSystem::WorkerLoop(uint32_t workerIndex)
{
	uint64_t seen = 0u;
	while (true)
	{
		// spin then sleep
		const auto spinUntil = std::chrono::steady_clock::now() + kSpinTime;
		while (m_nGeneration.load(std::memory_order_acquire) == seen &&
			   !m_bStop.load(std::memory_order_acquire) &&
			   std::chrono::steady_clock::now() < spinUntil)
		{
			for (int k = 0; k < 64; ++k) _mm_pause();
		}

		if (m_nGeneration.load(std::memory_order_acquire) == seen)
		{
			std::unique_lock lock(m_mutex);
			m_wake.wait(lock, [&]
			{
				return m_bStop.load(std::memory_order_acquire) ||
					   m_nGeneration.load(std::memory_order_acquire) != seen;
			});
		}
		if (m_bStop.load(std::memory_order_acquire)) return;

		seen = m_nGeneration.load(std::memory_order_acquire);
		RunItems(workerIndex);
		m_nActiveWorkers.fetch_sub(1u, std::memory_order_acq_rel);
	}
}
