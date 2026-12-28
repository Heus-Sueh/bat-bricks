#pragma once

#include "port/graphics/d3d9_backend.hpp"
#include "port/win32/compat_include/d3d9.h"

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <vector>

namespace batbricks::win32 {

inline std::atomic<uint64_t> g_presented_frame_count{0};

class DxvkDevice9Proxy final : public IDirect3DDevice9 {
public:
  DxvkDevice9Proxy(IDirect3DDevice9 *inner, uint32_t width, uint32_t height, HWND window)
      : inner_(inner), width_(width), height_(height), window_(window) {
    if (const char *cap = std::getenv("BAT_BRICKS_CAPTURE_DIR"); cap && *cap) {
      capture_dir_ = cap;
      std::error_code ec;
      std::filesystem::create_directories(capture_dir_, ec);
    }
    if (const char *mf = std::getenv("BAT_BRICKS_MAX_FRAMES"); mf && *mf) {
      max_frames_ = std::strtoull(mf, nullptr, 10);
    }
    if (const char *st = std::getenv("BAT_BRICKS_CAPTURE_STRIDE"); st && *st) {
      capture_stride_ = std::strtoull(st, nullptr, 10);
      if (capture_stride_ == 0u) capture_stride_ = 1u;
    }
    log_render_ = (std::getenv("BAT_BRICKS_LOG_RENDER") != nullptr);
  }

  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppv) override { return inner_->QueryInterface(riid, ppv); }
  ULONG STDMETHODCALLTYPE AddRef(void) override {
    inner_->AddRef();
    return ++refs_;
  }
  ULONG STDMETHODCALLTYPE Release(void) override {
    inner_->Release();
    ULONG r = --refs_;
    if (r == 0) delete this;
    return r;
  }

  HRESULT STDMETHODCALLTYPE TestCooperativeLevel(void) override { return inner_->TestCooperativeLevel(); }
  UINT STDMETHODCALLTYPE GetAvailableTextureMem(void) override { return inner_->GetAvailableTextureMem(); }
  HRESULT STDMETHODCALLTYPE EvictManagedResources(void) override { return inner_->EvictManagedResources(); }
  HRESULT STDMETHODCALLTYPE GetDirect3D(IDirect3D9 **pp) override { return inner_->GetDirect3D(pp); }
  HRESULT STDMETHODCALLTYPE GetDeviceCaps(D3DCAPS9 *p) override { return inner_->GetDeviceCaps(p); }
  HRESULT STDMETHODCALLTYPE GetDisplayMode(UINT s, D3DDISPLAYMODE *p) override { return inner_->GetDisplayMode(s, p); }
  HRESULT STDMETHODCALLTYPE GetCreationParameters(D3DDEVICE_CREATION_PARAMETERS *p) override { return inner_->GetCreationParameters(p); }
  HRESULT STDMETHODCALLTYPE SetCursorProperties(UINT x, UINT y, IDirect3DSurface9 *c) override { return inner_->SetCursorProperties(x, y, c); }
  void STDMETHODCALLTYPE SetCursorPosition(int x, int y, DWORD f) override { inner_->SetCursorPosition(x, y, f); }
  BOOL STDMETHODCALLTYPE ShowCursor(BOOL b) override { return inner_->ShowCursor(b); }
  HRESULT STDMETHODCALLTYPE CreateAdditionalSwapChain(D3DPRESENT_PARAMETERS *pp, IDirect3DSwapChain9 **sc) override {
    D3DPRESENT_PARAMETERS local = *pp;
    local.Windowed = TRUE;
    local.FullScreen_RefreshRateInHz = 0;
    return inner_->CreateAdditionalSwapChain(&local, sc);
  }
  HRESULT STDMETHODCALLTYPE GetSwapChain(UINT i, IDirect3DSwapChain9 **sc) override { return inner_->GetSwapChain(i, sc); }
  UINT STDMETHODCALLTYPE GetNumberOfSwapChains(void) override { return inner_->GetNumberOfSwapChains(); }

  HRESULT STDMETHODCALLTYPE Reset(D3DPRESENT_PARAMETERS *pPP) override {
    if (!pPP) return D3DERR_INVALIDCALL;
    D3DPRESENT_PARAMETERS local = *pPP;
    local.Windowed = TRUE;
    local.FullScreen_RefreshRateInHz = 0;
    if (local.BackBufferWidth > 0 && local.BackBufferHeight > 0) {
      width_ = local.BackBufferWidth;
      height_ = local.BackBufferHeight;
      HWND target = local.hDeviceWindow ? local.hDeviceWindow : window_;
      if (target) SetWindowPos(target, nullptr, 0, 0, static_cast<int>(width_), static_cast<int>(height_), 0);
    }
    return inner_->Reset(&local);
  }

  HRESULT STDMETHODCALLTYPE Present(const RECT *s, const RECT *d, HWND w, const RGNDATA *r) override {
    const uint64_t frame_idx = ++frame_count_;
    g_presented_frame_count.store(frame_idx, std::memory_order_relaxed);
    const uint64_t draws = frame_draws_;
    const uint64_t clears = frame_clears_;
    frame_draws_ = 0;
    frame_clears_ = 0;
    uint64_t nonzero = 0;
    bool captured = false;
    if (!capture_dir_.empty() &&
        (frame_idx == 1u || (frame_idx % capture_stride_) == 0u || (draws > 0u && !saw_nonblack_))) {
      nonzero = CaptureBackBufferPpm(frame_idx, (frame_idx == 1u || (frame_idx % capture_stride_) == 0u));
      captured = true;
    }
    const HRESULT hr = inner_->Present(s, d, w, r);
    if (frame_idx == 1u || (frame_idx % 60u) == 0u || (captured && nonzero > 0u && !saw_nonblack_)) {
      if (nonzero > 0u) saw_nonblack_ = true;
      std::fprintf(stderr,
                   "[bat-bricks:d3d9] Presented frame #%llu (%ux%u, draws=%llu, clears=%llu, vs=%llu, ps=%llu, nonzero=%llu, hr=0x%08lx)\n",
                   static_cast<unsigned long long>(frame_idx), width_, height_,
                   static_cast<unsigned long long>(draws), static_cast<unsigned long long>(clears),
                   static_cast<unsigned long long>(vs_created_), static_cast<unsigned long long>(ps_created_),
                   static_cast<unsigned long long>(nonzero), static_cast<unsigned long>(hr));
    }
    if (max_frames_ > 0u && frame_idx >= max_frames_) {
      std::fprintf(stderr, "[bat-bricks:d3d9] Reached BAT_BRICKS_MAX_FRAMES=%llu — exiting cleanly.\n",
                   static_cast<unsigned long long>(max_frames_));
      std::fflush(stderr);
      std::_Exit(0);
    }
    return hr;
  }

  HRESULT STDMETHODCALLTYPE GetBackBuffer(UINT a, UINT b, D3DBACKBUFFER_TYPE c, IDirect3DSurface9 **d) override { return inner_->GetBackBuffer(a, b, c, d); }
  HRESULT STDMETHODCALLTYPE GetRasterStatus(UINT a, D3DRASTER_STATUS *b) override { return inner_->GetRasterStatus(a, b); }
  HRESULT STDMETHODCALLTYPE SetDialogBoxMode(BOOL a) override { return inner_->SetDialogBoxMode(a); }
  void STDMETHODCALLTYPE SetGammaRamp(UINT a, DWORD b, const D3DGAMMARAMP *c) override { inner_->SetGammaRamp(a, b, c); }
  void STDMETHODCALLTYPE GetGammaRamp(UINT a, D3DGAMMARAMP *b) override { inner_->GetGammaRamp(a, b); }
  HRESULT STDMETHODCALLTYPE CreateTexture(UINT w, UINT h, UINT l, DWORD u, D3DFORMAT f, D3DPOOL p, IDirect3DTexture9 **t, HANDLE *sh) override {
    const HRESULT hr = inner_->CreateTexture(w, h, l, u, f, p, t, sh);
    if (hr != D3D_OK && log_render_) {
      std::fprintf(stderr, "[bat-bricks:d3d9] CreateTexture(%ux%u l=%u u=0x%x fmt=0x%x pool=%d) FAILED hr=0x%08lx\n",
                   w, h, l, static_cast<unsigned>(u), static_cast<unsigned>(f), static_cast<int>(p),
                   static_cast<unsigned long>(hr));
    }
    return hr;
  }
  HRESULT STDMETHODCALLTYPE CreateVolumeTexture(UINT w, UINT h, UINT d, UINT l, DWORD u, D3DFORMAT f, D3DPOOL p, IDirect3DVolumeTexture9 **t, HANDLE *sh) override { return inner_->CreateVolumeTexture(w, h, d, l, u, f, p, t, sh); }
  HRESULT STDMETHODCALLTYPE CreateCubeTexture(UINT e, UINT l, DWORD u, D3DFORMAT f, D3DPOOL p, IDirect3DCubeTexture9 **t, HANDLE *sh) override {
    const HRESULT hr = inner_->CreateCubeTexture(e, l, u, f, p, t, sh);
    if (hr != D3D_OK && log_render_) {
      std::fprintf(stderr, "[bat-bricks:d3d9] CreateCubeTexture(%u l=%u u=0x%x fmt=0x%x pool=%d) FAILED hr=0x%08lx\n",
                   e, l, static_cast<unsigned>(u), static_cast<unsigned>(f), static_cast<int>(p),
                   static_cast<unsigned long>(hr));
    }
    return hr;
  }
  HRESULT STDMETHODCALLTYPE CreateVertexBuffer(UINT l, DWORD u, DWORD fvf, D3DPOOL p, IDirect3DVertexBuffer9 **vb, HANDLE *sh) override { return inner_->CreateVertexBuffer(l, u, fvf, p, vb, sh); }
  HRESULT STDMETHODCALLTYPE CreateIndexBuffer(UINT l, DWORD u, D3DFORMAT f, D3DPOOL p, IDirect3DIndexBuffer9 **ib, HANDLE *sh) override { return inner_->CreateIndexBuffer(l, u, f, p, ib, sh); }
  HRESULT STDMETHODCALLTYPE CreateRenderTarget(UINT w, UINT h, D3DFORMAT f, D3DMULTISAMPLE_TYPE m, DWORD q, BOOL lk, IDirect3DSurface9 **s, HANDLE *sh) override {
    const HRESULT hr = inner_->CreateRenderTarget(w, h, f, m, q, lk, s, sh);
    if (hr != D3D_OK && log_render_) {
      std::fprintf(stderr, "[bat-bricks:d3d9] CreateRenderTarget(%ux%u fmt=0x%x ms=%d) FAILED hr=0x%08lx\n",
                   w, h, static_cast<unsigned>(f), static_cast<int>(m), static_cast<unsigned long>(hr));
    }
    return hr;
  }
  HRESULT STDMETHODCALLTYPE CreateDepthStencilSurface(UINT w, UINT h, D3DFORMAT f, D3DMULTISAMPLE_TYPE m, DWORD q, BOOL d, IDirect3DSurface9 **s, HANDLE *sh) override {
    const HRESULT hr = inner_->CreateDepthStencilSurface(w, h, f, m, q, d, s, sh);
    if (hr != D3D_OK && log_render_) {
      std::fprintf(stderr, "[bat-bricks:d3d9] CreateDepthStencilSurface(%ux%u fmt=0x%x ms=%d) FAILED hr=0x%08lx\n",
                   w, h, static_cast<unsigned>(f), static_cast<int>(m), static_cast<unsigned long>(hr));
    }
    return hr;
  }
  HRESULT STDMETHODCALLTYPE UpdateSurface(IDirect3DSurface9 *a, const RECT *b, IDirect3DSurface9 *c, const POINT *d) override { return inner_->UpdateSurface(a, b, c, d); }
  HRESULT STDMETHODCALLTYPE UpdateTexture(IDirect3DBaseTexture9 *a, IDirect3DBaseTexture9 *b) override { return inner_->UpdateTexture(a, b); }
  HRESULT STDMETHODCALLTYPE GetRenderTargetData(IDirect3DSurface9 *a, IDirect3DSurface9 *b) override { return inner_->GetRenderTargetData(a, b); }
  HRESULT STDMETHODCALLTYPE GetFrontBufferData(UINT a, IDirect3DSurface9 *b) override { return inner_->GetFrontBufferData(a, b); }
  HRESULT STDMETHODCALLTYPE StretchRect(IDirect3DSurface9 *a, const RECT *b, IDirect3DSurface9 *c, const RECT *d, D3DTEXTUREFILTERTYPE e) override { return inner_->StretchRect(a, b, c, d, e); }
  HRESULT STDMETHODCALLTYPE ColorFill(IDirect3DSurface9 *a, const RECT *b, D3DCOLOR c) override { return inner_->ColorFill(a, b, c); }
  HRESULT STDMETHODCALLTYPE CreateOffscreenPlainSurface(UINT w, UINT h, D3DFORMAT f, D3DPOOL p, IDirect3DSurface9 **s, HANDLE *sh) override { return inner_->CreateOffscreenPlainSurface(w, h, f, p, s, sh); }
  HRESULT STDMETHODCALLTYPE SetRenderTarget(DWORD i, IDirect3DSurface9 *s) override { return inner_->SetRenderTarget(i, s); }
  HRESULT STDMETHODCALLTYPE GetRenderTarget(DWORD i, IDirect3DSurface9 **s) override { return inner_->GetRenderTarget(i, s); }
  HRESULT STDMETHODCALLTYPE SetDepthStencilSurface(IDirect3DSurface9 *s) override { return inner_->SetDepthStencilSurface(s); }
  HRESULT STDMETHODCALLTYPE GetDepthStencilSurface(IDirect3DSurface9 **s) override { return inner_->GetDepthStencilSurface(s); }
  HRESULT STDMETHODCALLTYPE BeginScene(void) override { return inner_->BeginScene(); }
  HRESULT STDMETHODCALLTYPE EndScene(void) override { return inner_->EndScene(); }
  HRESULT STDMETHODCALLTYPE Clear(DWORD a, const D3DRECT *b, DWORD c, D3DCOLOR d, float e, DWORD f) override {
    ++frame_clears_;
    return inner_->Clear(a, b, c, d, e, f);
  }
  HRESULT STDMETHODCALLTYPE SetTransform(D3DTRANSFORMSTATETYPE a, const D3DMATRIX *b) override { return inner_->SetTransform(a, b); }
  HRESULT STDMETHODCALLTYPE GetTransform(D3DTRANSFORMSTATETYPE a, D3DMATRIX *b) override { return inner_->GetTransform(a, b); }
  HRESULT STDMETHODCALLTYPE MultiplyTransform(D3DTRANSFORMSTATETYPE a, const D3DMATRIX *b) override { return inner_->MultiplyTransform(a, b); }
  HRESULT STDMETHODCALLTYPE SetViewport(const D3DVIEWPORT9 *a) override { return inner_->SetViewport(a); }
  HRESULT STDMETHODCALLTYPE GetViewport(D3DVIEWPORT9 *a) override { return inner_->GetViewport(a); }
  HRESULT STDMETHODCALLTYPE SetMaterial(const D3DMATERIAL9 *a) override { return inner_->SetMaterial(a); }
  HRESULT STDMETHODCALLTYPE GetMaterial(D3DMATERIAL9 *a) override { return inner_->GetMaterial(a); }
  HRESULT STDMETHODCALLTYPE SetLight(DWORD a, const D3DLIGHT9 *b) override { return inner_->SetLight(a, b); }
  HRESULT STDMETHODCALLTYPE GetLight(DWORD a, D3DLIGHT9 *b) override { return inner_->GetLight(a, b); }
  HRESULT STDMETHODCALLTYPE LightEnable(DWORD a, BOOL b) override { return inner_->LightEnable(a, b); }
  HRESULT STDMETHODCALLTYPE GetLightEnable(DWORD a, BOOL *b) override { return inner_->GetLightEnable(a, b); }
  HRESULT STDMETHODCALLTYPE SetClipPlane(DWORD a, const float *b) override { return inner_->SetClipPlane(a, b); }
  HRESULT STDMETHODCALLTYPE GetClipPlane(DWORD a, float *b) override { return inner_->GetClipPlane(a, b); }
  HRESULT STDMETHODCALLTYPE SetRenderState(D3DRENDERSTATETYPE a, DWORD b) override { return inner_->SetRenderState(a, b); }
  HRESULT STDMETHODCALLTYPE GetRenderState(D3DRENDERSTATETYPE a, DWORD *b) override { return inner_->GetRenderState(a, b); }
  HRESULT STDMETHODCALLTYPE CreateStateBlock(D3DSTATEBLOCKTYPE a, IDirect3DStateBlock9 **b) override { return inner_->CreateStateBlock(a, b); }
  HRESULT STDMETHODCALLTYPE BeginStateBlock(void) override { return inner_->BeginStateBlock(); }
  HRESULT STDMETHODCALLTYPE EndStateBlock(IDirect3DStateBlock9 **a) override { return inner_->EndStateBlock(a); }
  HRESULT STDMETHODCALLTYPE SetClipStatus(const D3DCLIPSTATUS9 *a) override { return inner_->SetClipStatus(a); }
  HRESULT STDMETHODCALLTYPE GetClipStatus(D3DCLIPSTATUS9 *a) override { return inner_->GetClipStatus(a); }
  HRESULT STDMETHODCALLTYPE GetTexture(DWORD a, IDirect3DBaseTexture9 **b) override { return inner_->GetTexture(a, b); }
  HRESULT STDMETHODCALLTYPE SetTexture(DWORD a, IDirect3DBaseTexture9 *b) override { return inner_->SetTexture(a, b); }
  HRESULT STDMETHODCALLTYPE GetTextureStageState(DWORD a, D3DTEXTURESTAGESTATETYPE b, DWORD *c) override { return inner_->GetTextureStageState(a, b, c); }
  HRESULT STDMETHODCALLTYPE SetTextureStageState(DWORD a, D3DTEXTURESTAGESTATETYPE b, DWORD c) override { return inner_->SetTextureStageState(a, b, c); }
  HRESULT STDMETHODCALLTYPE GetSamplerState(DWORD a, D3DSAMPLERSTATETYPE b, DWORD *c) override { return inner_->GetSamplerState(a, b, c); }
  HRESULT STDMETHODCALLTYPE SetSamplerState(DWORD a, D3DSAMPLERSTATETYPE b, DWORD c) override { return inner_->SetSamplerState(a, b, c); }
  HRESULT STDMETHODCALLTYPE ValidateDevice(DWORD *a) override { return inner_->ValidateDevice(a); }
  HRESULT STDMETHODCALLTYPE SetPaletteEntries(UINT a, const PALETTEENTRY *b) override { return inner_->SetPaletteEntries(a, b); }
  HRESULT STDMETHODCALLTYPE GetPaletteEntries(UINT a, PALETTEENTRY *b) override { return inner_->GetPaletteEntries(a, b); }
  HRESULT STDMETHODCALLTYPE SetCurrentTexturePalette(UINT a) override { return inner_->SetCurrentTexturePalette(a); }
  HRESULT STDMETHODCALLTYPE GetCurrentTexturePalette(UINT *a) override { return inner_->GetCurrentTexturePalette(a); }
  HRESULT STDMETHODCALLTYPE SetScissorRect(const RECT *a) override { return inner_->SetScissorRect(a); }
  HRESULT STDMETHODCALLTYPE GetScissorRect(RECT *a) override { return inner_->GetScissorRect(a); }
  HRESULT STDMETHODCALLTYPE SetSoftwareVertexProcessing(BOOL a) override { return inner_->SetSoftwareVertexProcessing(a); }
  BOOL STDMETHODCALLTYPE GetSoftwareVertexProcessing(void) override { return inner_->GetSoftwareVertexProcessing(); }
  HRESULT STDMETHODCALLTYPE SetNPatchMode(float a) override { return inner_->SetNPatchMode(a); }
  float STDMETHODCALLTYPE GetNPatchMode(void) override { return inner_->GetNPatchMode(); }
  HRESULT STDMETHODCALLTYPE DrawPrimitive(D3DPRIMITIVETYPE a, UINT b, UINT c) override { ++frame_draws_; return inner_->DrawPrimitive(a, b, c); }
  HRESULT STDMETHODCALLTYPE DrawIndexedPrimitive(D3DPRIMITIVETYPE a, INT b, UINT c, UINT d, UINT e, UINT f) override { ++frame_draws_; return inner_->DrawIndexedPrimitive(a, b, c, d, e, f); }
  HRESULT STDMETHODCALLTYPE DrawPrimitiveUP(D3DPRIMITIVETYPE a, UINT b, const void *c, UINT d) override { ++frame_draws_; return inner_->DrawPrimitiveUP(a, b, c, d); }
  HRESULT STDMETHODCALLTYPE DrawIndexedPrimitiveUP(D3DPRIMITIVETYPE a, UINT b, UINT c, UINT d, const void *e, D3DFORMAT f, const void *g, UINT h) override { ++frame_draws_; return inner_->DrawIndexedPrimitiveUP(a, b, c, d, e, f, g, h); }
  HRESULT STDMETHODCALLTYPE ProcessVertices(UINT a, UINT b, UINT c, IDirect3DVertexBuffer9 *d, IDirect3DVertexDeclaration9 *e, DWORD f) override { return inner_->ProcessVertices(a, b, c, d, e, f); }
  HRESULT STDMETHODCALLTYPE CreateVertexDeclaration(const D3DVERTEXELEMENT9 *a, IDirect3DVertexDeclaration9 **b) override {
    const HRESULT hr = inner_->CreateVertexDeclaration(a, b);
    if (hr != D3D_OK && log_render_) {
      std::fprintf(stderr, "[bat-bricks:d3d9] CreateVertexDeclaration FAILED hr=0x%08lx\n", static_cast<unsigned long>(hr));
    }
    return hr;
  }
  HRESULT STDMETHODCALLTYPE SetVertexDeclaration(IDirect3DVertexDeclaration9 *a) override { return inner_->SetVertexDeclaration(a); }
  HRESULT STDMETHODCALLTYPE GetVertexDeclaration(IDirect3DVertexDeclaration9 **a) override { return inner_->GetVertexDeclaration(a); }
  HRESULT STDMETHODCALLTYPE SetFVF(DWORD a) override { return inner_->SetFVF(a); }
  HRESULT STDMETHODCALLTYPE GetFVF(DWORD *a) override { return inner_->GetFVF(a); }
  HRESULT STDMETHODCALLTYPE CreateVertexShader(const DWORD *a, IDirect3DVertexShader9 **b) override {
    const HRESULT hr = inner_->CreateVertexShader(a, b);
    if (hr == D3D_OK) ++vs_created_;
    else if (log_render_) {
      std::fprintf(stderr, "[bat-bricks:d3d9] CreateVertexShader FAILED hr=0x%08lx\n", static_cast<unsigned long>(hr));
    }
    return hr;
  }
  HRESULT STDMETHODCALLTYPE SetVertexShader(IDirect3DVertexShader9 *a) override { return inner_->SetVertexShader(a); }
  HRESULT STDMETHODCALLTYPE GetVertexShader(IDirect3DVertexShader9 **a) override { return inner_->GetVertexShader(a); }
  HRESULT STDMETHODCALLTYPE SetVertexShaderConstantF(UINT a, const float *b, UINT c) override { return inner_->SetVertexShaderConstantF(a, b, c); }
  HRESULT STDMETHODCALLTYPE GetVertexShaderConstantF(UINT a, float *b, UINT c) override { return inner_->GetVertexShaderConstantF(a, b, c); }
  HRESULT STDMETHODCALLTYPE SetVertexShaderConstantI(UINT a, const int *b, UINT c) override { return inner_->SetVertexShaderConstantI(a, b, c); }
  HRESULT STDMETHODCALLTYPE GetVertexShaderConstantI(UINT a, int *b, UINT c) override { return inner_->GetVertexShaderConstantI(a, b, c); }
  HRESULT STDMETHODCALLTYPE SetVertexShaderConstantB(UINT a, const BOOL *b, UINT c) override { return inner_->SetVertexShaderConstantB(a, b, c); }
  HRESULT STDMETHODCALLTYPE GetVertexShaderConstantB(UINT a, BOOL *b, UINT c) override { return inner_->GetVertexShaderConstantB(a, b, c); }
  HRESULT STDMETHODCALLTYPE SetStreamSource(UINT a, IDirect3DVertexBuffer9 *b, UINT c, UINT d) override { return inner_->SetStreamSource(a, b, c, d); }
  HRESULT STDMETHODCALLTYPE GetStreamSource(UINT a, IDirect3DVertexBuffer9 **b, UINT *c, UINT *d) override { return inner_->GetStreamSource(a, b, c, d); }
  HRESULT STDMETHODCALLTYPE SetStreamSourceFreq(UINT a, UINT b) override { return inner_->SetStreamSourceFreq(a, b); }
  HRESULT STDMETHODCALLTYPE GetStreamSourceFreq(UINT a, UINT *b) override { return inner_->GetStreamSourceFreq(a, b); }
  HRESULT STDMETHODCALLTYPE SetIndices(IDirect3DIndexBuffer9 *a) override { return inner_->SetIndices(a); }
  HRESULT STDMETHODCALLTYPE GetIndices(IDirect3DIndexBuffer9 **a) override { return inner_->GetIndices(a); }
  HRESULT STDMETHODCALLTYPE CreatePixelShader(const DWORD *a, IDirect3DPixelShader9 **b) override {
    const HRESULT hr = inner_->CreatePixelShader(a, b);
    if (hr == D3D_OK) ++ps_created_;
    else if (log_render_) {
      std::fprintf(stderr, "[bat-bricks:d3d9] CreatePixelShader FAILED hr=0x%08lx\n", static_cast<unsigned long>(hr));
    }
    return hr;
  }
  HRESULT STDMETHODCALLTYPE SetPixelShader(IDirect3DPixelShader9 *a) override { return inner_->SetPixelShader(a); }
  HRESULT STDMETHODCALLTYPE GetPixelShader(IDirect3DPixelShader9 **a) override { return inner_->GetPixelShader(a); }
  HRESULT STDMETHODCALLTYPE SetPixelShaderConstantF(UINT a, const float *b, UINT c) override { return inner_->SetPixelShaderConstantF(a, b, c); }
  HRESULT STDMETHODCALLTYPE GetPixelShaderConstantF(UINT a, float *b, UINT c) override { return inner_->GetPixelShaderConstantF(a, b, c); }
  HRESULT STDMETHODCALLTYPE SetPixelShaderConstantI(UINT a, const int *b, UINT c) override { return inner_->SetPixelShaderConstantI(a, b, c); }
  HRESULT STDMETHODCALLTYPE GetPixelShaderConstantI(UINT a, int *b, UINT c) override { return inner_->GetPixelShaderConstantI(a, b, c); }
  HRESULT STDMETHODCALLTYPE SetPixelShaderConstantB(UINT a, const BOOL *b, UINT c) override { return inner_->SetPixelShaderConstantB(a, b, c); }
  HRESULT STDMETHODCALLTYPE GetPixelShaderConstantB(UINT a, BOOL *b, UINT c) override { return inner_->GetPixelShaderConstantB(a, b, c); }
  HRESULT STDMETHODCALLTYPE DrawRectPatch(UINT a, const float *b, const D3DRECTPATCH_INFO *c) override { return inner_->DrawRectPatch(a, b, c); }
  HRESULT STDMETHODCALLTYPE DrawTriPatch(UINT a, const float *b, const D3DTRIPATCH_INFO *c) override { return inner_->DrawTriPatch(a, b, c); }
  HRESULT STDMETHODCALLTYPE DeletePatch(UINT a) override { return inner_->DeletePatch(a); }
  HRESULT STDMETHODCALLTYPE CreateQuery(D3DQUERYTYPE a, IDirect3DQuery9 **b) override { return inner_->CreateQuery(a, b); }

private:
  uint64_t CaptureBackBufferPpm(uint64_t frame_idx, bool force_write) {
    uint64_t nonzero = 0;
    IDirect3DSurface9 *bb = nullptr;
    if (inner_->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &bb) != D3D_OK || !bb) return 0;
    D3DSURFACE_DESC desc{};
    if (bb->GetDesc(&desc) != D3D_OK || desc.Width == 0 || desc.Height == 0) {
      bb->Release();
      return 0;
    }
    IDirect3DSurface9 *sys = nullptr;
    if (inner_->CreateOffscreenPlainSurface(desc.Width, desc.Height, desc.Format, D3DPOOL_SYSTEMMEM, &sys, nullptr) !=
            D3D_OK ||
        !sys) {
      bb->Release();
      return 0;
    }
    if (inner_->GetRenderTargetData(bb, sys) == D3D_OK) {
      D3DLOCKED_RECT lr{};
      if (sys->LockRect(&lr, nullptr, D3DLOCK_READONLY) == D3D_OK && lr.pBits) {
        std::vector<uint8_t> rgb(static_cast<size_t>(desc.Width) * static_cast<size_t>(desc.Height) * 3u);
        for (uint32_t y = 0; y < desc.Height; ++y) {
          const auto *src = static_cast<const uint8_t *>(lr.pBits) + static_cast<size_t>(y) * static_cast<size_t>(lr.Pitch);
          uint8_t *dst = rgb.data() + static_cast<size_t>(y) * static_cast<size_t>(desc.Width) * 3u;
          for (uint32_t x = 0; x < desc.Width; ++x) {
            const uint8_t r = src[x * 4 + 2];
            const uint8_t g = src[x * 4 + 1];
            const uint8_t b = src[x * 4 + 0];
            dst[x * 3 + 0] = r;
            dst[x * 3 + 1] = g;
            dst[x * 3 + 2] = b;
            if ((r | g | b) != 0u) ++nonzero;
          }
        }
        sys->UnlockRect();
        if (force_write || nonzero > 0u) {
          char fname[64];
          std::snprintf(fname, sizeof(fname), "frame_%06llu.ppm", static_cast<unsigned long long>(frame_idx));
          batbricks::graphics::WritePpmP6(capture_dir_ / fname, desc.Width, desc.Height, rgb.data());
        }
      }
    }
    sys->Release();
    bb->Release();
    return nonzero;
  }

  std::atomic<uint32_t> refs_{1};
  IDirect3DDevice9 *inner_ = nullptr;
  uint32_t width_ = 640;
  uint32_t height_ = 480;
  HWND window_ = nullptr;
  uint64_t frame_count_ = 0;
  uint64_t max_frames_ = 0;
  uint64_t capture_stride_ = 1;
  uint64_t frame_draws_ = 0;
  uint64_t frame_clears_ = 0;
  uint64_t vs_created_ = 0;
  uint64_t ps_created_ = 0;
  bool saw_nonblack_ = false;
  bool log_render_ = false;
  std::filesystem::path capture_dir_;
};

class DxvkD3D9Proxy final : public IDirect3D9 {
public:
  explicit DxvkD3D9Proxy(IDirect3D9 *inner) : inner_(inner) {}

  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppv) override { return inner_->QueryInterface(riid, ppv); }
  ULONG STDMETHODCALLTYPE AddRef(void) override {
    inner_->AddRef();
    return ++refs_;
  }
  ULONG STDMETHODCALLTYPE Release(void) override {
    inner_->Release();
    ULONG r = --refs_;
    if (r == 0) delete this;
    return r;
  }

  HRESULT STDMETHODCALLTYPE RegisterSoftwareDevice(void *p) override { return inner_->RegisterSoftwareDevice(p); }
  UINT STDMETHODCALLTYPE GetAdapterCount(void) override { return inner_->GetAdapterCount(); }
  HRESULT STDMETHODCALLTYPE GetAdapterIdentifier(UINT a, DWORD f, D3DADAPTER_IDENTIFIER9 *id) override { return inner_->GetAdapterIdentifier(a, f, id); }
  UINT STDMETHODCALLTYPE GetAdapterModeCount(UINT a, D3DFORMAT f) override { return inner_->GetAdapterModeCount(a, f); }
  HRESULT STDMETHODCALLTYPE EnumAdapterModes(UINT a, D3DFORMAT f, UINT m, D3DDISPLAYMODE *out) override { return inner_->EnumAdapterModes(a, f, m, out); }
  HRESULT STDMETHODCALLTYPE GetAdapterDisplayMode(UINT a, D3DDISPLAYMODE *out) override { return inner_->GetAdapterDisplayMode(a, out); }
  HRESULT STDMETHODCALLTYPE CheckDeviceType(UINT a, D3DDEVTYPE t, D3DFORMAT af, D3DFORMAT bf, BOOL w) override {
    HRESULT hr = inner_->CheckDeviceType(a, t, af, bf, w);
    return (hr == D3D_OK || w) ? hr : inner_->CheckDeviceType(a, t, af, bf, TRUE);
  }
  HRESULT STDMETHODCALLTYPE CheckDeviceFormat(UINT a, D3DDEVTYPE t, D3DFORMAT af, DWORD u, D3DRESOURCETYPE rt, D3DFORMAT cf) override {
    return inner_->CheckDeviceFormat(a, t, af, u, rt, cf);
  }
  HRESULT STDMETHODCALLTYPE CheckDeviceMultiSampleType(UINT a, D3DDEVTYPE t, D3DFORMAT sf, BOOL w, D3DMULTISAMPLE_TYPE ms, DWORD *q) override {
    HRESULT hr = inner_->CheckDeviceMultiSampleType(a, t, sf, w, ms, q);
    return (hr == D3D_OK || w) ? hr : inner_->CheckDeviceMultiSampleType(a, t, sf, TRUE, ms, q);
  }
  HRESULT STDMETHODCALLTYPE CheckDepthStencilMatch(UINT a, D3DDEVTYPE t, D3DFORMAT af, D3DFORMAT rtf, D3DFORMAT dsf) override {
    return inner_->CheckDepthStencilMatch(a, t, af, rtf, dsf);
  }
  HRESULT STDMETHODCALLTYPE CheckDeviceFormatConversion(UINT a, D3DDEVTYPE t, D3DFORMAT sf, D3DFORMAT df) override {
    return inner_->CheckDeviceFormatConversion(a, t, sf, df);
  }
  HRESULT STDMETHODCALLTYPE GetDeviceCaps(UINT a, D3DDEVTYPE t, D3DCAPS9 *c) override { return inner_->GetDeviceCaps(a, t, c); }
  HMONITOR STDMETHODCALLTYPE GetAdapterMonitor(UINT a) override { return inner_->GetAdapterMonitor(a); }

  HRESULT STDMETHODCALLTYPE CreateDevice(UINT adapter, D3DDEVTYPE dev_type, HWND focus_win, DWORD flags,
                                         D3DPRESENT_PARAMETERS *pp, IDirect3DDevice9 **out_dev) override {
    if (!pp || !out_dev) return D3DERR_INVALIDCALL;
    D3DPRESENT_PARAMETERS local = *pp;
    local.Windowed = TRUE;
    local.FullScreen_RefreshRateInHz = 0;
    HWND target = local.hDeviceWindow ? local.hDeviceWindow : focus_win;
    const uint32_t w = local.BackBufferWidth ? local.BackBufferWidth : 800u;
    const uint32_t h = local.BackBufferHeight ? local.BackBufferHeight : 600u;
    if (target) {
      SetWindowPos(target, nullptr, 0, 0, static_cast<int>(w), static_cast<int>(h), 0);
    }
    IDirect3DDevice9 *raw = nullptr;
    const HRESULT hr = inner_->CreateDevice(adapter, dev_type, focus_win, flags, &local, &raw);
    if (hr != D3D_OK || !raw) {
      *out_dev = nullptr;
      return hr;
    }
    std::fprintf(stderr, "[bat-bricks:d3d9] dxvk-native CreateDevice succeeded (%ux%u windowed, dev=%p)\n",
                 w, h, static_cast<void *>(raw));
    *out_dev = new DxvkDevice9Proxy(raw, w, h, target);
    return D3D_OK;
  }

private:
  std::atomic<uint32_t> refs_{1};
  IDirect3D9 *inner_ = nullptr;
};

} // namespace batbricks::win32
