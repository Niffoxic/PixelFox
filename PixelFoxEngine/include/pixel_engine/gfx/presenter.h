// pixelfox by niffoxic mit
#pragma once

#include <d3d11.h>
#include <dxgi1_5.h>
#include <wrl/client.h>

#include "image.h"

namespace pixel_engine
{
	// present cpu frame scaled
	class PEPresenter final
	{
	public:
		PEPresenter() = default;
		~PEPresenter();

		PEPresenter(const PEPresenter&)            = delete;
		PEPresenter& operator=(const PEPresenter&) = delete;

		bool Init(HWND window, int width, int height);
		void Resize(int width, int height);

		// upload frame and present
		void Present(const PEPixel* pixels, int width, int height, bool vsync);

		// window pos to frame
		bool WindowToFrame(int wx, int wy, int frameW, int frameH, float& fx, float& fy) const;

	private:
		bool CreateTexture(int width, int height);
		void CreateTargets();
		void ComputeViewport(int frameW, int frameH, D3D11_VIEWPORT& vp) const;

	private:
		Microsoft::WRL::ComPtr<ID3D11Device>             m_device;
		Microsoft::WRL::ComPtr<ID3D11DeviceContext>      m_context;
		Microsoft::WRL::ComPtr<IDXGISwapChain1>          m_swapchain;
		Microsoft::WRL::ComPtr<ID3D11RenderTargetView>   m_rtv;
		Microsoft::WRL::ComPtr<ID3D11Texture2D>          m_texture;
		Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_srv;
		Microsoft::WRL::ComPtr<ID3D11VertexShader>       m_vs;
		Microsoft::WRL::ComPtr<ID3D11PixelShader>        m_ps;
		Microsoft::WRL::ComPtr<ID3D11SamplerState>       m_sampler;

		HWND m_hWnd{ nullptr };
		int  m_nWindowW{ 0 }, m_nWindowH{ 0 };
		int  m_nTexW{ 0 }, m_nTexH{ 0 };
		bool m_bTearingSupported{ false };
	};
} // namespace pixel engine
