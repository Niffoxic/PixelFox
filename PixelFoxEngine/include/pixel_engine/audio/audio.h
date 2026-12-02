// pixelfox by niffoxic mit
#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

struct IXAudio2;
struct IXAudio2MasteringVoice;
struct IXAudio2SourceVoice;

namespace pixel_engine
{
	// decoded interleaved float samples
	struct PESound
	{
		std::vector<float> samples;
		uint32_t sampleRate{ 48000 };
		uint32_t channels{ 1 };
		uint64_t loopStart{ 0 }; // in frames
		uint64_t loopEnd{ 0 };

		uint64_t Frames() const noexcept { return channels ? samples.size() / channels : 0; }

		// loads wav or ogg
		static std::shared_ptr<PESound> Load(const std::string& path);
	};

	enum class PEBus : uint8_t { Music, Sfx, Ui, Count };

	struct PEPlayParams
	{
		float volume{ 1.0f };
		float pitch { 1.0f };
		float pan   { 0.0f }; // left to right
		PEBus bus   { PEBus::Sfx };
		bool  loop  { false };
		float fadeIn{ 0.0f }; // fade in seconds
	};

	// generation checked voice handle
	struct PEVoiceHandle
	{
		uint32_t index{ 0xFFFFFFFFu };
		uint32_t generation{ 0 };
		bool Valid() const noexcept { return index != 0xFFFFFFFFu; }
	};

	// software stereo mixer
	class PEAudio final
	{
	public:
		static constexpr uint32_t kRate      = 48000;
		static constexpr uint32_t kBlock     = 480; // ten ms per block
		static constexpr uint32_t kBlocks    = 4; // queued blocks
		static constexpr uint32_t kMaxVoices = 64;

		PEAudio();
		~PEAudio();

		PEAudio(const PEAudio&)            = delete;
		PEAudio& operator=(const PEAudio&) = delete;

		// false without audio device
		bool Init();
		bool Active() const noexcept { return m_bActive; }

		PEVoiceHandle Play(const std::shared_ptr<PESound>& sound, const PEPlayParams& params = {});
		void Stop(PEVoiceHandle handle, float fadeOut = 0.0f);
		void SetVolume(PEVoiceHandle handle, float volume, float fadeSeconds = 0.0f);
		bool IsPlaying(PEVoiceHandle handle) const;
		void StopAll(PEBus bus, float fadeOut = 0.0f);

		void  SetBusVolume(PEBus bus, float volume);
		float BusVolume(PEBus bus) const;
		void  SetMasterVolume(float volume) { m_fMaster.store(volume); }

		// mixes frames into out
		void Mix(float* out, uint32_t frames);
		uint32_t ActiveVoices() const;

	private:
		struct Voice
		{
			std::shared_ptr<PESound> sound;
			double   position{ 0.0 }; // in source frames
			double   step{ 1.0 };
			float    volume{ 1.0f }, target{ 1.0f }, fadeRate{ 0.0f };
			float    panL{ 1.0f }, panR{ 1.0f };
			PEBus    bus{ PEBus::Sfx };
			bool     loop{ false };
			bool     stopping{ false };
			bool     active{ false };
			uint32_t generation{ 0 };
		};

		class Callback;
		void SubmitBlock();

	private:
		IXAudio2*               m_pXAudio{ nullptr };
		IXAudio2MasteringVoice* m_pMaster{ nullptr };
		IXAudio2SourceVoice*    m_pSource{ nullptr };
		std::unique_ptr<Callback> m_pCallback;

		mutable std::mutex m_mutex;
		std::array<Voice, kMaxVoices> m_voices{};
		std::array<std::atomic<float>, static_cast<size_t>(PEBus::Count)> m_busVolume{};
		std::atomic<float> m_fMaster{ 1.0f };

		std::vector<float> m_blocks; // ring of stereo blocks
		uint32_t m_nNextBlock{ 0 };
		bool m_bActive{ false };
	};
} // namespace pixel engine
