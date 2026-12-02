// pixelfox by niffoxic mit
#include "pch.h"
#include "image.h"

#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>

#include "pixel_engine/utilities/logger/logger.h"

pixel_engine::PEImage::PEImage(int width, int height, PEPixel fill)
	: m_nWidth(width), m_nHeight(height),
	  m_pixels(static_cast<size_t>(width) * static_cast<size_t>(height), fill)
{
}

std::unique_ptr<pixel_engine::PEImage> pixel_engine::PEImage::LoadPNG(const std::string& path)
{
	using Microsoft::WRL::ComPtr;

	// init com for wic
	const HRESULT coInit = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
	(void)coInit;

	ComPtr<IWICImagingFactory> factory;
	if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))))
		return nullptr;

	const std::wstring wide(path.begin(), path.end());

	ComPtr<IWICBitmapDecoder> decoder;
	if (FAILED(factory->CreateDecoderFromFilename(wide.c_str(), nullptr, GENERIC_READ,
		WICDecodeMetadataCacheOnDemand, &decoder)))
	{
		logger::error("PEImage: can't open '{}'", path);
		return nullptr;
	}

	ComPtr<IWICBitmapFrameDecode> frame;
	if (FAILED(decoder->GetFrame(0, &frame))) return nullptr;

	ComPtr<IWICFormatConverter> converter;
	if (FAILED(factory->CreateFormatConverter(&converter))) return nullptr;
	if (FAILED(converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppPRGBA,
		WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom)))
		return nullptr;

	UINT w = 0, h = 0;
	converter->GetSize(&w, &h);

	auto image = std::make_unique<PEImage>(static_cast<int>(w), static_cast<int>(h));
	const UINT stride = w * 4u;
	if (FAILED(converter->CopyPixels(nullptr, stride, stride * h, reinterpret_cast<BYTE*>(image->Data()))))
		return nullptr;

	return image;
}

bool pixel_engine::PEImage::LoadNormalMap(const std::string& path, bool flipGreen)
{
	auto map = LoadPNG(path);
	if (!map || map->Width() != m_nWidth || map->Height() != m_nHeight) return false;

	m_normals.resize(m_pixels.size());
	for (size_t i = 0; i < m_pixels.size(); ++i)
	{
		// opaque normal map pixels
		const PEPixel n = map->Data()[i];
		const uint32_t g = PixelG(n);
		m_normals[i] = PackRGBA(PixelR(n), flipGreen ? 255u - g : g, PixelB(n), PixelA(m_pixels[i]));
	}
	return true;
}

bool pixel_engine::PEImage::SavePNG(const std::string& path, const PEPixel* pixels, int width, int height)
{
	using Microsoft::WRL::ComPtr;
	(void)CoInitializeEx(nullptr, COINIT_MULTITHREADED);
	ComPtr<IWICImagingFactory> factory;
	if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory)))) return false;

	const std::wstring wide(path.begin(), path.end());
	ComPtr<IWICStream> stream;
	if (FAILED(factory->CreateStream(&stream)) || FAILED(stream->InitializeFromFilename(wide.c_str(), GENERIC_WRITE))) return false;
	ComPtr<IWICBitmapEncoder> encoder;
	if (FAILED(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)) ||
		FAILED(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache))) return false;
	ComPtr<IWICBitmapFrameEncode> frame;
	if (FAILED(encoder->CreateNewFrame(&frame, nullptr)) || FAILED(frame->Initialize(nullptr))) return false;
	frame->SetSize(static_cast<UINT>(width), static_cast<UINT>(height));
	// swap bgra to rgba
	WICPixelFormatGUID format = GUID_WICPixelFormat32bppRGBA;
	frame->SetPixelFormat(&format);
	std::vector<PEPixel> copy(pixels, pixels + static_cast<size_t>(width) * height);
	if (format == GUID_WICPixelFormat32bppBGRA)
		for (auto& p : copy) p = PackRGBA(PixelB(p), PixelG(p), PixelR(p), PixelA(p));
	else if (format != GUID_WICPixelFormat32bppRGBA) return false;
	const UINT stride = static_cast<UINT>(width) * 4u;
	if (FAILED(frame->WritePixels(static_cast<UINT>(height), stride, stride * static_cast<UINT>(height),
		reinterpret_cast<BYTE*>(copy.data())))) return false;
	return SUCCEEDED(frame->Commit()) && SUCCEEDED(encoder->Commit());
}

void pixel_engine::PEImage::GenerateNormals(float strength)
{
	const int w = m_nWidth, h = m_nHeight;
	if (w <= 0 || h <= 0) return;

	// height from brightness and edge
	std::vector<float> height(static_cast<size_t>(w) * h, 0.0f);
	std::vector<uint8_t> dist(static_cast<size_t>(w) * h, 0u);

	auto alphaAt = [&](int x, int y) -> uint32_t
	{
		if (x < 0 || y < 0 || x >= w || y >= h) return 0u;
		return PixelA(m_pixels[static_cast<size_t>(y) * w + x]);
	};

	for (int y = 0; y < h; ++y)
		for (int x = 0; x < w; ++x)
		{
			if (alphaAt(x, y) < 128u) continue;
			uint8_t d = 4u;
			for (int r = 1; r <= 4 && d == 4u; ++r)
				if (alphaAt(x - r, y) < 128u || alphaAt(x + r, y) < 128u ||
					alphaAt(x, y - r) < 128u || alphaAt(x, y + r) < 128u)
					d = static_cast<uint8_t>(r - 1);
			dist[static_cast<size_t>(y) * w + x] = d;
		}

	for (int y = 0; y < h; ++y)
		for (int x = 0; x < w; ++x)
		{
			const PEPixel p = m_pixels[static_cast<size_t>(y) * w + x];
			const uint32_t a = PixelA(p);
			if (a == 0u) continue;
			// unpremultiply for brightness
			const float inv  = 255.0f / static_cast<float>(a);
			const float luma = (0.299f * PixelR(p) + 0.587f * PixelG(p) + 0.114f * PixelB(p)) * inv / 255.0f;
			const float bulge = static_cast<float>(dist[static_cast<size_t>(y) * w + x]) / 4.0f;
			height[static_cast<size_t>(y) * w + x] = 0.45f * std::min(luma, 1.0f) + 0.55f * bulge;
		}

	auto heightAt = [&](int x, int y)
	{
		x = std::clamp(x, 0, w - 1);
		y = std::clamp(y, 0, h - 1);
		return height[static_cast<size_t>(y) * w + x];
	};

	m_normals.assign(static_cast<size_t>(w) * h, PackRGBA(128, 128, 255, 0));
	for (int y = 0; y < h; ++y)
		for (int x = 0; x < w; ++x)
		{
			const uint32_t a = PixelA(m_pixels[static_cast<size_t>(y) * w + x]);
			if (a == 0u) continue;
			const float dx = (heightAt(x + 1, y) - heightAt(x - 1, y)) * strength;
			const float dy = (heightAt(x, y + 1) - heightAt(x, y - 1)) * strength;
			float nx = -dx, ny = -dy, nz = 1.0f;
			const float len = std::sqrt(nx * nx + ny * ny + nz * nz);
			nx /= len; ny /= len; nz /= len;
			m_normals[static_cast<size_t>(y) * w + x] = PackRGBA(
				static_cast<uint32_t>(nx * 127.0f + 128.0f),
				static_cast<uint32_t>(ny * 127.0f + 128.0f),
				static_cast<uint32_t>(nz * 127.0f + 128.0f),
				a);
		}
}
