// pixelfox by niffoxic mit
#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

namespace pixel_engine
{
	// persistent worker pool
	class PEJobSystem final
	{
	public:
		using Task = std::function<void(uint32_t index, uint32_t workerIndex)>;

		// negative means per core
		explicit PEJobSystem(int workerCount = -1);
		~PEJobSystem();

		PEJobSystem(const PEJobSystem&)            = delete;
		PEJobSystem& operator=(const PEJobSystem&) = delete;

		// runs task for each index
		void ParallelFor(uint32_t count, const Task& task);

		// workers plus caller
		uint32_t GetThreadCount() const noexcept { return static_cast<uint32_t>(m_workers.size()) + 1u; }

	private:
		void WorkerLoop(uint32_t workerIndex);
		void RunItems(uint32_t workerIndex);

	private:
		std::vector<std::thread> m_workers;

		std::mutex              m_mutex;
		std::condition_variable m_wake;

		const Task*            m_pTask{ nullptr };
		uint32_t               m_nCount{ 0u };
		std::atomic<uint32_t>  m_nNext{ 0u };
		std::atomic<uint32_t>  m_nRemaining{ 0u };
		std::atomic<uint64_t>  m_nGeneration{ 0u };
		std::atomic<uint32_t>  m_nActiveWorkers{ 0u };
		std::atomic<bool>      m_bStop{ false };
	};
} // namespace pixel engine
