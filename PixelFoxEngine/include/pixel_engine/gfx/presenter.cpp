// pixelfox by niffoxic mit
#include "pch.h"
#include "presenter.h"

#include <d3dcompiler.h>

#include <algorithm>
#include <cstring>

#include "pixel_engine/utilities/logger/logger.h"

using Microsoft::WRL::ComPtr;

namespace
{
	constexpr char kShader[] = R"(
		Texture2D    frame   : register(t0);
		SamplerState point_s : register(s0);
		struct VSOut { float4 pos : SV_Position; float2 uv : TEXCOORD0; };
		VSOut VS(uint id : SV_VertexID)
		{
			VSOut o;
			o.uv  = float2((id << 1) & 2, id & 2);
			o.pos = float4(o.uv * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
			return o;
		}
		float4 PS(VSOut i) : SV_Target { return frame.Sample(point_s, i.uv); }
	)";
}

pixel_engine::PEPresenter::~PEPresenter()
{
	if (m_swapchain) m_swapchain->SetFullscreenState(FALSE, nullptr);
}

bool pixel_engine::PEPresenter::Init(HWND window, int width, int height)
{
	m_hWnd = window;
	m_nWindowW = std::max(width, 1);
	m_nWindowH = std::max(height, 1);

	UINT flags = 0;
#if defined(_DEBUG)
	flags |= D3D11_CREATE_DEVICE_DEBUG;
#endif
	const D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0 };
	HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags, levels,
		ARRAYSIZE(levels), D3D11_SDK_VERSION, &m_device, nullptr, &m_context);
	if (FAILED(hr))
	{
		// retry without debug layer
		hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, levels,
			ARRAYSIZE(levels), D3D11_SDK_VERSION, &m_device, nullptr, &m_context);
		if (FAILED(hr)) { logger::error("PEPresenter: D3D11CreateDevice failed (0x{:08X})", static_cast<uint32_t>(hr)); return false; }
	}

	ComPtr<IDXGIDevice> dxgiDevice;
	ComPtr<IDXGIAdapter> adapter;
	ComPtr<IDXGIFactory2> factory;
	m_device.As(&dxgiDevice);
	dxgiDevice->GetAdapter(&adapter);
	adapter->GetParent(IID_PPV_ARGS(&factory));

	ComPtr<IDXGIFactory5> factory5;
	if (SUCCEEDED(factory.As(&factory5)))
	{
		BOOL allow = FALSE;
		if (SUCCEEDED(factory5->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING, &allow, sizeof(allow))))
			m_bTearingSupported = allow == TRUE;
	}

	DXGI_SWAP_CHAIN_DESC1 sd{};
	sd.Width       = static_cast<UINT>(m_nWindowW);
	sd.Height      = static_cast<UINT>(m_nWindowH);
	sd.Format      = DXGI_FORMAT_R8G8B8A8_UNORM;
	sd.SampleDesc  = { 1, 0 };
	sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
	sd.BufferCount = 2;
	sd.SwapEffect  = DXGI_SWAP_EFFECT_FLIP_DISCARD;
	sd.Flags       = m_bTearingSupported ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0u;

	hr = factory->CreateSwapChainForHwnd(m_device.Get(), window, &sd, nullptr, nullptr, &m_swapchain);
	if (FAILED(hr)) { logger::error("PEPresenter: CreateSwapChainForHwnd failed (0x{:08X})", static_cast<uint32_t>(hr)); return false; }
	factory->MakeWindowAssociation(window, DXGI_MWA_NO_ALT_ENTER);

	ComPtr<ID3DBlob> vsBlob, psBlob, err;
	if (FAILED(D3DCompile(kShader, sizeof(kShader) - 1, nullptr, nullptr, nullptr, "VS", "vs_5_0", 0, 0, &vsBlob, &err)) ||
		FAILED(D3DCompile(kShader, sizeof(kShader) - 1, nullptr, nullptr, nullptr, "PS", "ps_5_0", 0, 0, &psBlob, &err)))
	{
		logger::error("PEPresenter: shader compile failed: {}", err ? static_cast<const char*>(err->GetBufferPointer()) : "?");
		return false;
	}
	m_device->CreateVertexShader(vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(), nullptr, &m_vs);
	m_device->CreatePixelShader(psBlob->GetBufferPointer(), psBlob->GetBufferSize(), nullptr, &m_ps);

	D3D11_SAMPLER_DESC samp{};
	samp.Filter   = D3D11_FILTER_MIN_MAG_MIP_POINT;
	samp.AddressU = samp.AddressV = samp.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
	samp.MaxLOD   = D3D11_FLOAT32_MAX;
	m_device->CreateSamplerState(&samp, &m_sampler);

	CreateTargets();
	return true;
}

void pixel_engine::PEPresenter::CreateTargets()
{
	ComPtr<ID3D11Texture2D> back;
	m_swapchain->GetBuffer(0, IID_PPV_ARGS(&back));
	m_device->CreateRenderTargetView(back.Get(), nullptr, m_rtv.ReleaseAndGetAddressOf());
}

void pixel_engine::PEPresenter::Resize(int width, int height)
{
	// skip resize when minimised
	if (width <= 0 || height <= 0 || !m_swapchain) return;
	if (width == m_nWindowW && height == m_nWindowH) return;

	m_nWindowW = width;
	m_nWindowH = height;
	m_context->OMSetRenderTargets(0, nullptr, nullptr);
	m_rtv.Reset();
	m_swapchain->ResizeBuffers(0, static_cast<UINT>(width), static_cast<UINT>(height), DXGI_FORMAT_UNKNOWN,
		m_bTearingSupported ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0u);
	CreateTargets();
}

bool pixel_engine::PEPresenter::CreateTexture(int width, int height)
{
	D3D11_TEXTURE2D_DESC td{};
	td.Width          = static_cast<UINT>(width);
	td.Height         = static_cast<UINT>(height);
	td.MipLevels      = 1;
	td.ArraySize      = 1;
	td.Format         = DXGI_FORMAT_R8G8B8A8_UNORM;
	td.SampleDesc     = { 1, 0 };
	td.Usage          = D3D11_USAGE_DYNAMIC;
	td.BindFlags      = D3D11_BIND_SHADER_RESOURCE;
	td.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;

	m_srv.Reset();
	m_texture.Reset();
	if (FAILED(m_device->CreateTexture2D(&td, nullptr, &m_texture))) return false;
	if (FAILED(m_device->CreateShaderResourceView(m_texture.Get(), nullptr, &m_srv))) return false;
	m_nTexW = width;
	m_nTexH = height;
	return true;
}

void pixel_engine::PEPresenter::ComputeViewport(int frameW, int frameH, D3D11_VIEWPORT& vp) const
{
	// largest integer scale
	int scale = std::max(1, std::min(m_nWindowW / frameW, m_nWindowH / frameH));
	float w = static_cast<float>(frameW * scale), h = static_cast<float>(frameH * scale);

	// shrink keeping aspect ratio
	if (m_nWindowW < frameW || m_nWindowH < frameH)
	{
		const float s = std::min(static_cast<float>(m_nWindowW) / frameW, static_cast<float>(m_nWindowH) / frameH);
		w = frameW * s; h = frameH * s;
	}

	vp.Width    = w;
	vp.Height   = h;
	vp.TopLeftX = std::floor((m_nWindowW - w) * 0.5f);
	vp.TopLeftY = std::floor((m_nWindowH - h) * 0.5f);
	vp.MinDepth = 0.0f;
	vp.MaxDepth = 1.0f;
}

bool pixel_engine::PEPresenter::WindowToFrame(int wx, int wy, int frameW, int frameH, float& fx, float& fy) const
{
	D3D11_VIEWPORT vp{};
	ComputeViewport(frameW, frameH, vp);
	fx = (wx - vp.TopLeftX) / vp.Width * frameW;
	fy = (wy - vp.TopLeftY) / vp.Height * frameH;
	return fx >= 0.0f && fy >= 0.0f && fx < frameW && fy < frameH;
}

void pixel_engine::PEPresenter::Present(const PEPixel* pixels, int width, int height, bool vsync)
{
	if (!m_swapchain || !pixels) return;
	if (width != m_nTexW || height != m_nTexH)
		if (!CreateTexture(width, height)) return;

	D3D11_MAPPED_SUBRESOURCE mapped{};
	if (SUCCEEDED(m_context->Map(m_texture.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
	{
		const size_t rowBytes = static_cast<size_t>(width) * sizeof(PEPixel);
		for (int y = 0; y < height; ++y)
			std::memcpy(static_cast<uint8_t*>(mapped.pData) + static_cast<size_t>(y) * mapped.RowPitch,
				pixels + static_cast<size_t>(y) * width, rowBytes);
		m_context->Unmap(m_texture.Get(), 0);
	}

	// letterbox colour
	const float black[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
	m_context->OMSetRenderTargets(1, m_rtv.GetAddressOf(), nullptr);
	m_context->ClearRenderTargetView(m_rtv.Get(), black);

	D3D11_VIEWPORT vp{};
	ComputeViewport(width, height, vp);
	m_context->RSSetViewports(1, &vp);
	m_context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	m_context->IASetInputLayout(nullptr);
	m_context->VSSetShader(m_vs.Get(), nullptr, 0);
	m_context->PSSetShader(m_ps.Get(), nullptr, 0);
	m_context->PSSetShaderResources(0, 1, m_srv.GetAddressOf());
	m_context->PSSetSamplers(0, 1, m_sampler.GetAddressOf());
	m_context->Draw(3, 0);

	const UINT flags = (!vsync && m_bTearingSupported) ? DXGI_PRESENT_ALLOW_TEARING : 0u;
	m_swapchain->Present(vsync ? 1u : 0u, flags);
}
