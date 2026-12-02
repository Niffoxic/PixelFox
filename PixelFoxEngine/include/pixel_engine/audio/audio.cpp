// pixelfox by niffoxic mit
#include "pch.h"
#include "audio.h"

#include <xaudio2.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>

#include "pixel_engine/utilities/logger/logger.h"

#pragma comment(lib, "xaudio2.lib")

// declare used vorbis functions
extern "C"
{
	typedef struct stb_vorbis stb_vorbis;
	typedef struct { unsigned int sample_rate; int channels; unsigned int setup_memory_required;
		unsigned int setup_temp_memory_required; unsigned int temp_memory_required; int max_frame_size; } stb_vorbis_info;
	typedef struct { char* vendor; int comment_list_length; char** comment_list; } stb_vorbis_comment;
	stb_vorbis* stb_vorbis_open_filename(const char* filename, int* error, const void* alloc);
	stb_vorbis_info stb_vorbis_get_info(stb_vorbis* f);
	stb_vorbis_comment stb_vorbis_get_comment(stb_vorbis* f);
	int stb_vorbis_get_samples_float_interleaved(stb_vorbis* f, int channels, float* buffer, int num_floats);
	void stb_vorbis_close(stb_vorbis* f);
}

namespace
{
	std::shared_ptr<pixel_engine::PESound> LoadWav(const std::string& path)
	{
		std::ifstream in(path, std::ios::binary);
		if (!in) return nullptr;
		std::vector<uint8_t> data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
		if (data.size() < 44 || std::memcmp(data.data(), "RIFF", 4) != 0 || std::memcmp(data.data() + 8, "WAVE", 4) != 0) return nullptr;

		uint16_t format = 0, channels = 0, bits = 0;
		uint32_t rate = 0;
		const uint8_t* pcm = nullptr;
		uint32_t pcmBytes = 0;
		for (size_t p = 12; p + 8 <= data.size();)
		{
			uint32_t size = 0;
			std::memcpy(&size, data.data() + p + 4, 4);
			if (p + 8 + size > data.size()) break;
			if (std::memcmp(data.data() + p, "fmt ", 4) == 0 && size >= 16)
			{
				std::memcpy(&format, data.data() + p + 8, 2);
				std::memcpy(&channels, data.data() + p + 10, 2);
				std::memcpy(&rate, data.data() + p + 12, 4);
				std::memcpy(&bits, data.data() + p + 22, 2);
				if (format == 0xFFFE && size >= 26) std::memcpy(&format, data.data() + p + 32, 2); // extensible sub format
			}
			else if (std::memcmp(data.data() + p, "data", 4) == 0)
			{
				pcm = data.data() + p + 8;
				pcmBytes = size;
			}
			p += 8 + size + (size & 1);
		}
		if (!pcm || channels == 0 || channels > 2 || rate == 0) return nullptr;

		auto s = std::make_shared<pixel_engine::PESound>();
		s->sampleRate = rate;
		s->channels = channels;
		const uint32_t bytesPer = bits / 8;
		const size_t count = pcmBytes / bytesPer;
		s->samples.resize(count);
		for (size_t i = 0; i < count; ++i)
		{
			const uint8_t* b = pcm + i * bytesPer;
			float v = 0.0f;
			if (format == 3 && bits == 32) std::memcpy(&v, b, 4);
			else if (bits == 16) { int16_t x; std::memcpy(&x, b, 2); v = x / 32768.0f; }
			else if (bits == 24) { const int32_t x = (b[0] << 8 | b[1] << 16 | b[2] << 24) >> 8; v = x / 8388608.0f; }
			else if (bits == 32) { int32_t x; std::memcpy(&x, b, 4); v = static_cast<float>(x / 2147483648.0); }
			else if (bits == 8)  v = (b[0] - 128) / 128.0f;
			s->samples[i] = v;
		}
		return s;
	}

	std::shared_ptr<pixel_engine::PESound> LoadOgg(const std::string& path)
	{
		int err = 0;
		stb_vorbis* v = stb_vorbis_open_filename(path.c_str(), &err, nullptr);
		if (!v) return nullptr;
		const stb_vorbis_info info = stb_vorbis_get_info(v);
		auto s = std::make_shared<pixel_engine::PESound>();
		s->sampleRate = info.sample_rate;
		s->channels = static_cast<uint32_t>(std::clamp(info.channels, 1, 2));

		// loop points from comments
		const stb_vorbis_comment c = stb_vorbis_get_comment(v);
		for (int i = 0; i < c.comment_list_length; ++i)
		{
			const std::string kv = c.comment_list[i];
			const auto eq = kv.find('=');
			if (eq == std::string::npos) continue;
			std::string key = kv.substr(0, eq);
			std::transform(key.begin(), key.end(), key.begin(), ::toupper);
			const uint64_t value = std::strtoull(kv.c_str() + eq + 1, nullptr, 10);
			if (key == "LOOPSTART")  s->loopStart = value;
			if (key == "LOOPLENGTH") s->loopEnd = value; // converted below
		}

		std::vector<float> chunk(4096 * s->channels);
		while (true)
		{
			const int frames = stb_vorbis_get_samples_float_interleaved(v, static_cast<int>(s->channels), chunk.data(), static_cast<int>(chunk.size()));
			if (frames <= 0) break;
			s->samples.insert(s->samples.end(), chunk.begin(), chunk.begin() + frames * s->channels);
		}
		stb_vorbis_close(v);
		if (s->loopEnd) s->loopEnd = std::min<uint64_t>(s->loopStart + s->loopEnd, s->Frames());
		return s;
	}
}

std::shared_ptr<pixel_engine::PESound> pixel_engine::PESound::Load(const std::string& path)
{
	std::string ext = path.size() > 4 ? path.substr(path.size() - 4) : "";
	std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
	auto s = ext == ".ogg" ? LoadOgg(path) : LoadWav(path);
	if (!s) logger::warning("PESound: can't load '{}'", path);
	return s;
}

// xaudio2 callback

class pixel_engine::PEAudio::Callback final : public IXAudio2VoiceCallback
{
public:
	explicit Callback(PEAudio& audio) : m_audio(audio) {}
	void STDMETHODCALLTYPE OnBufferEnd(void*) override { m_audio.SubmitBlock(); }
	void STDMETHODCALLTYPE OnVoiceProcessingPassStart(UINT32) override {}
	void STDMETHODCALLTYPE OnVoiceProcessingPassEnd() override {}
	void STDMETHODCALLTYPE OnStreamEnd() override {}
	void STDMETHODCALLTYPE OnBufferStart(void*) override {}
	void STDMETHODCALLTYPE OnLoopEnd(void*) override {}
	void STDMETHODCALLTYPE OnVoiceError(void*, HRESULT) override {}
private:
	PEAudio& m_audio;
};

pixel_engine::PEAudio::PEAudio()
{
	for (auto& b : m_busVolume) b.store(1.0f);
}

pixel_engine::PEAudio::~PEAudio()
{
	if (m_pSource) { m_pSource->Stop(); m_pSource->DestroyVoice(); }
	if (m_pMaster) m_pMaster->DestroyVoice();
	if (m_pXAudio) m_pXAudio->Release();
}

bool pixel_engine::PEAudio::Init()
{
	if (FAILED(XAudio2Create(&m_pXAudio, 0, XAUDIO2_DEFAULT_PROCESSOR))) return false;
	if (FAILED(m_pXAudio->CreateMasteringVoice(&m_pMaster, 2, kRate)))
	{
		logger::warning("PEAudio: no audio device, sound disabled");
		return false;
	}

	WAVEFORMATEX fmt{};
	fmt.wFormatTag      = WAVE_FORMAT_IEEE_FLOAT;
	fmt.nChannels       = 2;
	fmt.nSamplesPerSec  = kRate;
	fmt.wBitsPerSample  = 32;
	fmt.nBlockAlign     = fmt.nChannels * fmt.wBitsPerSample / 8;
	fmt.nAvgBytesPerSec = fmt.nSamplesPerSec * fmt.nBlockAlign;

	m_pCallback = std::make_unique<Callback>(*this);
	if (FAILED(m_pXAudio->CreateSourceVoice(&m_pSource, &fmt, 0, 1.0f, m_pCallback.get()))) return false;

	m_blocks.assign(static_cast<size_t>(kBlocks) * kBlock * 2, 0.0f);
	for (uint32_t i = 0; i < kBlocks; ++i) SubmitBlock();
	m_pSource->Start();
	m_bActive = true;
	return true;
}

void pixel_engine::PEAudio::SubmitBlock()
{
	float* block = m_blocks.data() + static_cast<size_t>(m_nNextBlock) * kBlock * 2;
	m_nNextBlock = (m_nNextBlock + 1) % kBlocks;
	Mix(block, kBlock);

	XAUDIO2_BUFFER buf{};
	buf.AudioBytes = kBlock * 2 * sizeof(float);
	buf.pAudioData = reinterpret_cast<const BYTE*>(block);
	m_pSource->SubmitSourceBuffer(&buf);
}

void pixel_engine::PEAudio::Mix(float* out, uint32_t frames)
{
	std::fill_n(out, static_cast<size_t>(frames) * 2, 0.0f);
	const float master = m_fMaster.load();
	float bus[static_cast<size_t>(PEBus::Count)];
	for (size_t b = 0; b < std::size(bus); ++b) bus[b] = m_busVolume[b].load() * master;

	std::lock_guard lock(m_mutex);
	for (Voice& v : m_voices)
	{
		if (!v.active) continue;
		const PESound& s = *v.sound;
		const uint64_t total = s.Frames();
		// last usable frame position
		const uint64_t loopEnd = std::min<uint64_t>(s.loopEnd ? s.loopEnd : total, total - 1);
		const double   loopLen = static_cast<double>(loopEnd) - static_cast<double>(s.loopStart);
		const float gainBus = bus[static_cast<size_t>(v.bus)];
		const uint32_t ch = s.channels;

		for (uint32_t i = 0; i < frames; ++i)
		{
			// wrap loops end oneshots
			if (v.loop && loopLen > 0.0 && v.position >= static_cast<double>(loopEnd))
				v.position -= loopLen;
			if (v.position >= static_cast<double>(total - 1) || total < 2) { v.active = false; break; }

			// linear interpolation
			const uint64_t i0 = static_cast<uint64_t>(v.position);
			const float t = static_cast<float>(v.position - static_cast<double>(i0));
			float l, r;
			if (ch == 1)
			{
				const float a = s.samples[i0], b = s.samples[i0 + 1];
				l = r = a + (b - a) * t;
			}
			else
			{
				const float* p = &s.samples[i0 * 2];
				l = p[0] + (p[2] - p[0]) * t;
				r = p[1] + (p[3] - p[1]) * t;
			}

			// per sample volume fade
			if (v.fadeRate != 0.0f)
			{
				v.volume += v.fadeRate;
				if ((v.fadeRate > 0 && v.volume >= v.target) || (v.fadeRate < 0 && v.volume <= v.target))
				{
					v.volume = v.target; v.fadeRate = 0.0f;
					if (v.stopping) { v.active = false; break; }
				}
			}

			const float g = v.volume * gainBus;
			out[i * 2]     += l * g * v.panL;
			out[i * 2 + 1] += r * g * v.panR;
			v.position += v.step;
		}
		if (!v.active) v.sound.reset();
	}

	// soft knee limiter
	for (uint32_t i = 0; i < frames * 2; ++i)
	{
		const float x = out[i], ax = std::fabs(x);
		if (ax > 0.7f) out[i] = std::copysign(0.7f + 0.3f * std::tanh((ax - 0.7f) / 0.3f), x);
	}
}

pixel_engine::PEVoiceHandle pixel_engine::PEAudio::Play(const std::shared_ptr<PESound>& sound, const PEPlayParams& p)
{
	if (!sound || sound->Frames() < 2) return {};
	std::lock_guard lock(m_mutex);

	// free slot or steal
	uint32_t slot = kMaxVoices;
	for (uint32_t i = 0; i < kMaxVoices; ++i) if (!m_voices[i].active) { slot = i; break; }
	if (slot == kMaxVoices)
	{
		float quietest = 1e9f;
		for (uint32_t i = 0; i < kMaxVoices; ++i)
			if (m_voices[i].bus != PEBus::Music && m_voices[i].volume < quietest) { quietest = m_voices[i].volume; slot = i; }
		if (slot == kMaxVoices) return {};
	}

	Voice& v = m_voices[slot];
	const uint32_t gen = v.generation + 1;
	v = {};
	v.generation = gen;
	v.sound    = sound;
	v.step     = static_cast<double>(sound->sampleRate) / kRate * std::max(p.pitch, 0.01f);
	v.bus      = p.bus;
	v.loop     = p.loop;
	const float pan = std::clamp(p.pan, -1.0f, 1.0f);
	// equal power pan
	v.panL = std::cos((pan + 1.0f) * 0.25f * 3.14159265f) * 1.41421356f;
	v.panR = std::sin((pan + 1.0f) * 0.25f * 3.14159265f) * 1.41421356f;
	if (p.fadeIn > 0.0f)
	{
		v.volume = 0.0f; v.target = p.volume;
		v.fadeRate = p.volume / (p.fadeIn * kRate);
	}
	else v.volume = v.target = p.volume;
	v.active = true;
	return { slot, gen };
}

void pixel_engine::PEAudio::Stop(PEVoiceHandle h, float fadeOut)
{
	if (!h.Valid() || h.index >= kMaxVoices) return;
	std::lock_guard lock(m_mutex);
	Voice& v = m_voices[h.index];
	if (!v.active || v.generation != h.generation) return;
	if (fadeOut <= 0.0f) { v.active = false; v.sound.reset(); return; }
	v.stopping = true;
	v.target = 0.0f;
	v.fadeRate = -std::max(v.volume, 0.001f) / (fadeOut * kRate);
}

void pixel_engine::PEAudio::SetVolume(PEVoiceHandle h, float volume, float fadeSeconds)
{
	if (!h.Valid() || h.index >= kMaxVoices) return;
	std::lock_guard lock(m_mutex);
	Voice& v = m_voices[h.index];
	if (!v.active || v.generation != h.generation) return;
	if (fadeSeconds <= 0.0f) { v.volume = v.target = volume; v.fadeRate = 0.0f; return; }
	v.target = volume;
	v.fadeRate = (volume - v.volume) / (fadeSeconds * kRate);
}

bool pixel_engine::PEAudio::IsPlaying(PEVoiceHandle h) const
{
	if (!h.Valid() || h.index >= kMaxVoices) return false;
	std::lock_guard lock(m_mutex);
	return m_voices[h.index].active && m_voices[h.index].generation == h.generation;
}

void pixel_engine::PEAudio::StopAll(PEBus bus, float fadeOut)
{
	for (uint32_t i = 0; i < kMaxVoices; ++i)
	{
		PEVoiceHandle h{};
		{
			std::lock_guard lock(m_mutex);
			if (!m_voices[i].active || m_voices[i].bus != bus) continue;
			h = { i, m_voices[i].generation };
		}
		Stop(h, fadeOut);
	}
}

uint32_t pixel_engine::PEAudio::ActiveVoices() const
{
	std::lock_guard lock(m_mutex);
	uint32_t n = 0;
	for (const auto& v : m_voices) n += v.active ? 1u : 0u;
	return n;
}

void pixel_engine::PEAudio::SetBusVolume(PEBus bus, float volume)
{
	m_busVolume[static_cast<size_t>(bus)].store(std::clamp(volume, 0.0f, 2.0f));
}

float pixel_engine::PEAudio::BusVolume(PEBus bus) const
{
	return m_busVolume[static_cast<size_t>(bus)].load();
}
