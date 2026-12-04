#pragma once

#include <atomic>
#include <cstring>
#include <vector>

#include "com/com_guid.hpp"
#include "com/com_object.hpp"
#include "com/com_pointer.hpp"
#include "com/com_private_data.hpp"
#include "d3d11_4.h"
#include "d3d11_resource.hpp"
#include "log/log.hpp"
#include "mullion_resource_initializer.hpp"
#include "util_env.hpp"
#include "winemetal.h"

namespace mullion {

/* D3D11_DECODER_PROFILE_H264_VLD_NOFGT: {1b81be68-a0c7-11d3-b984-00c04f2e73c5} */
inline constexpr GUID kDecoderProfileH264VldNoFgt = {
    0x1b81be68, 0xa0c7, 0x11d3, {0xb9, 0x84, 0x00, 0xc0, 0x4f, 0x2e, 0x73, 0xc5}
};

/* D3D11_DECODER_PROFILE_HEVC_VLD_MAIN: {5b11d51b-2f4c-4452-bcc3-09f2a1160cc0} */
inline constexpr GUID kDecoderProfileHevcVldMain = {
    0x5b11d51b, 0x2f4c, 0x4452, {0xbc, 0xc3, 0x09, 0xf2, 0xa1, 0x16, 0x0c, 0xc0}
};

/* DXVA_NoEncrypt: {1b81beD0-a0c7-11d3-b984-00c04f2e73c5} */
inline constexpr GUID kDxvaNoEncrypt = {
    0x1b81bed0, 0xa0c7, 0x11d3, {0xb9, 0x84, 0x00, 0xc0, 0x4f, 0x2e, 0x73, 0xc5}
};

inline bool IsSupportedVideoDecoderProfile(const GUID &guid, uint32_t *codec_out = nullptr) {
  if (guid == kDecoderProfileH264VldNoFgt) {
    if (codec_out)
      *codec_out = 0;
    return true;
  }
  if (guid == kDecoderProfileHevcVldMain) {
    if (codec_out)
      *codec_out = 1;
    return true;
  }
  return false;
}

class D3D11VideoDecoderOutputView final : public ComObject<ID3D11VideoDecoderOutputView> {
public:
  D3D11VideoDecoderOutputView(
      ID3D11Device *device, ID3D11Texture2D *texture, const D3D11_VIDEO_DECODER_OUTPUT_VIEW_DESC &desc
  )
      : device_(device), texture_(texture), desc_(desc) {}

  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppvObject) final {
    if (!ppvObject)
      return E_POINTER;
    *ppvObject = nullptr;
    if (riid == __uuidof(IUnknown) || riid == __uuidof(ID3D11DeviceChild) || riid == __uuidof(ID3D11View) ||
        riid == __uuidof(ID3D11VideoDecoderOutputView)) {
      *ppvObject = ref(this);
      return S_OK;
    }
    return E_NOINTERFACE;
  }

  void STDMETHODCALLTYPE GetDevice(ID3D11Device **ppDevice) final {
    if (ppDevice)
      *ppDevice = device_.ref();
  }

  HRESULT STDMETHODCALLTYPE GetPrivateData(REFGUID guid, UINT *pDataSize, void *pData) final {
    return private_data_.getData(guid, pDataSize, pData);
  }

  HRESULT STDMETHODCALLTYPE SetPrivateData(REFGUID guid, UINT DataSize, const void *pData) final {
    return private_data_.setData(guid, DataSize, pData);
  }

  HRESULT STDMETHODCALLTYPE SetPrivateDataInterface(REFGUID guid, const IUnknown *pData) final {
    return private_data_.setInterface(guid, pData);
  }

  void STDMETHODCALLTYPE GetResource(ID3D11Resource **ppResource) final {
    if (ppResource)
      *ppResource = texture_.ref();
  }

  void STDMETHODCALLTYPE GetDesc(D3D11_VIDEO_DECODER_OUTPUT_VIEW_DESC *pDesc) final {
    if (pDesc)
      *pDesc = desc_;
  }

  ID3D11Texture2D *GetTexture() const { return texture_.ptr(); }
  UINT GetArraySlice() const { return desc_.Texture2D.ArraySlice; }

private:
  Com<ID3D11Device> device_;
  Com<ID3D11Texture2D> texture_;
  D3D11_VIDEO_DECODER_OUTPUT_VIEW_DESC desc_;
  ComPrivateData private_data_;
};

class D3D11VideoDecoder final : public ComObject<ID3D11VideoDecoder> {
public:
  D3D11VideoDecoder(
      ID3D11Device *device, ResourceInitializer *initializer, const D3D11_VIDEO_DECODER_DESC &desc,
      const D3D11_VIDEO_DECODER_CONFIG &config, obj_handle_t vt_decoder
  )
      : device_(device), initializer_(initializer), desc_(desc), config_(config), vt_decoder_(vt_decoder) {
    pic_params_buf_.resize(4096);
    qmatrix_buf_.resize(1024);
    slice_buf_.resize(65536);
    bitstream_buf_.resize(2 * 1024 * 1024);
  }

  ~D3D11VideoDecoder() final {
    if (vt_decoder_)
      WMTVideoDecoderDestroy(vt_decoder_);
  }

  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppvObject) final {
    if (!ppvObject)
      return E_POINTER;
    *ppvObject = nullptr;
    if (riid == __uuidof(IUnknown) || riid == __uuidof(ID3D11DeviceChild) || riid == __uuidof(ID3D11VideoDecoder)) {
      *ppvObject = ref(this);
      return S_OK;
    }
    return E_NOINTERFACE;
  }

  void STDMETHODCALLTYPE GetDevice(ID3D11Device **ppDevice) final {
    if (ppDevice)
      *ppDevice = device_.ref();
  }

  HRESULT STDMETHODCALLTYPE GetPrivateData(REFGUID guid, UINT *pDataSize, void *pData) final {
    return private_data_.getData(guid, pDataSize, pData);
  }

  HRESULT STDMETHODCALLTYPE SetPrivateData(REFGUID guid, UINT DataSize, const void *pData) final {
    return private_data_.setData(guid, DataSize, pData);
  }

  HRESULT STDMETHODCALLTYPE SetPrivateDataInterface(REFGUID guid, const IUnknown *pData) final {
    return private_data_.setInterface(guid, pData);
  }

  HRESULT STDMETHODCALLTYPE
  GetCreationParameters(D3D11_VIDEO_DECODER_DESC *pVideoDesc, D3D11_VIDEO_DECODER_CONFIG *pConfig) final {
    if (pVideoDesc)
      *pVideoDesc = desc_;
    if (pConfig)
      *pConfig = config_;
    return S_OK;
  }

  HRESULT STDMETHODCALLTYPE GetDriverHandle(HANDLE *pDriverHandle) final {
    if (!pDriverHandle)
      return E_POINTER;
    *pDriverHandle = reinterpret_cast<HANDLE>(static_cast<uintptr_t>(vt_decoder_));
    return S_OK;
  }

  HRESULT BeginFrame(D3D11VideoDecoderOutputView *view) {
    if (!view)
      return E_INVALIDARG;
    current_view_ = view;
    pic_params_size_ = 0;
    qmatrix_size_ = 0;
    slice_size_ = 0;
    slice_count_ = 0;
    bitstream_size_ = 0;
    return S_OK;
  }

  HRESULT GetBuffer(D3D11_VIDEO_DECODER_BUFFER_TYPE type, UINT *buffer_size, void **buffer) {
    if (!buffer_size || !buffer)
      return E_POINTER;
    switch (type) {
    case D3D11_VIDEO_DECODER_BUFFER_PICTURE_PARAMETERS:
      *buffer_size = static_cast<UINT>(pic_params_buf_.size());
      *buffer = pic_params_buf_.data();
      return S_OK;
    case D3D11_VIDEO_DECODER_BUFFER_INVERSE_QUANTIZATION_MATRIX:
      *buffer_size = static_cast<UINT>(qmatrix_buf_.size());
      *buffer = qmatrix_buf_.data();
      return S_OK;
    case D3D11_VIDEO_DECODER_BUFFER_SLICE_CONTROL:
      *buffer_size = static_cast<UINT>(slice_buf_.size());
      *buffer = slice_buf_.data();
      return S_OK;
    case D3D11_VIDEO_DECODER_BUFFER_BITSTREAM:
      *buffer_size = static_cast<UINT>(bitstream_buf_.size());
      *buffer = bitstream_buf_.data();
      return S_OK;
    default:
      *buffer_size = 0;
      *buffer = nullptr;
      return E_INVALIDARG;
    }
  }

  HRESULT SubmitBuffers(UINT count, const D3D11_VIDEO_DECODER_BUFFER_DESC *descs) {
    if (!descs && count > 0)
      return E_INVALIDARG;
    for (UINT i = 0; i < count; i++) {
      const auto &d = descs[i];
      switch (d.BufferType) {
      case D3D11_VIDEO_DECODER_BUFFER_PICTURE_PARAMETERS:
        pic_params_size_ = d.DataSize;
        break;
      case D3D11_VIDEO_DECODER_BUFFER_INVERSE_QUANTIZATION_MATRIX:
        qmatrix_size_ = d.DataSize;
        break;
      case D3D11_VIDEO_DECODER_BUFFER_SLICE_CONTROL:
        slice_size_ = d.DataSize;
        slice_count_ = d.NumMBsInBuffer;
        break;
      case D3D11_VIDEO_DECODER_BUFFER_BITSTREAM:
        bitstream_size_ = d.DataSize;
        break;
      default:
        break;
      }
    }
    return S_OK;
  }

  HRESULT EndFrame(ID3D11DeviceContext *context) {
    Com<D3D11VideoDecoderOutputView> view = std::move(current_view_);
    if (!view || !context || !vt_decoder_)
      return E_FAIL;

    ID3D11Texture2D *tex = view->GetTexture();
    if (!tex)
      return E_FAIL;

    D3D11_TEXTURE2D_DESC tex_desc{};
    tex->GetDesc(&tex_desc);

    uint32_t out_w = desc_.SampleWidth ? desc_.SampleWidth : tex_desc.Width;
    uint32_t out_h = desc_.SampleHeight ? desc_.SampleHeight : tex_desc.Height;
    if (out_w > tex_desc.Width)
      out_w = tex_desc.Width;
    if (out_h > tex_desc.Height)
      out_h = tex_desc.Height;
    out_w &= ~1u;
    out_h &= ~1u;
    if (out_w == 0 || out_h == 0)
      return E_FAIL;

    /* DXVA_Slice_*_Short is 10 bytes (ConfigBitstreamRaw == 2); Long is 160 bytes */
    uint32_t slice_stride = (config_.ConfigBitstreamRaw == 2) ? 10u : 160u;
    uint32_t num_slices = slice_size_ / slice_stride;
    if (num_slices == 0)
      return S_OK;

    /* Fast path: zero-copy IOSurface -> MTLTexture GPU blit straight into Mullion's Y/UV Metal textures. */
    obj_handle_t dst_y_mtl = 0;
    obj_handle_t dst_uv_mtl = 0;
    static const bool disable_zerocopy = env::getEnvVar("MULLION_VT_NO_ZEROCOPY") == "1";
    if (!disable_zerocopy) {
      if (auto mtl_tex = GetTexture(tex); mtl_tex && mtl_tex->chroma && mtl_tex->current() && mtl_tex->chroma->current()) {
        if (initializer_) {
          if (uint64_t seq = initializer_->flushToWait())
            initializer_->wait(seq);
        }
        dst_y_mtl = mtl_tex->current()->texture().handle;
        dst_uv_mtl = mtl_tex->chroma->current()->texture().handle;
      }
    }

    uint32_t stride = tex_desc.Width;
    void *cpu_fallback = nullptr;
    if (!dst_y_mtl || !dst_uv_mtl) {
      size_t nv12_bytes = static_cast<size_t>(stride) * tex_desc.Height * 3u / 2u;
      if (nv12_scratch_.size() < nv12_bytes)
        nv12_scratch_.resize(nv12_bytes, 0);
      cpu_fallback = nv12_scratch_.data();
    }

    int32_t rc = WMTVideoDecoderDecode(
        vt_decoder_, pic_params_buf_.data(), pic_params_size_, qmatrix_size_ ? qmatrix_buf_.data() : nullptr,
        qmatrix_size_, slice_buf_.data(), num_slices, slice_stride, bitstream_buf_.data(), bitstream_size_, dst_y_mtl,
        dst_uv_mtl, view->GetArraySlice(), cpu_fallback, out_w, out_h, stride
    );
    if (rc != 0) {
      WARN("D3D11VideoDecoder: VideoToolbox decode failed (status ", rc, ")");
      return S_OK;
    }

    if (cpu_fallback) {
      D3D11_BOX box = {0, 0, 0, tex_desc.Width, tex_desc.Height, 1};
      UINT subresource = D3D11CalcSubresource(0, view->GetArraySlice(), tex_desc.MipLevels);
      context->UpdateSubresource(tex, subresource, &box, cpu_fallback, stride, 0);
    }
    return S_OK;
  }

private:
  Com<ID3D11Device> device_;
  ResourceInitializer *initializer_ = nullptr;
  D3D11_VIDEO_DECODER_DESC desc_;
  D3D11_VIDEO_DECODER_CONFIG config_;
  obj_handle_t vt_decoder_ = 0;
  ComPrivateData private_data_;

  Com<D3D11VideoDecoderOutputView> current_view_;
  std::vector<uint8_t> pic_params_buf_;
  std::vector<uint8_t> qmatrix_buf_;
  std::vector<uint8_t> slice_buf_;
  std::vector<uint8_t> bitstream_buf_;
  std::vector<uint8_t> nv12_scratch_;

  uint32_t pic_params_size_ = 0;
  uint32_t qmatrix_size_ = 0;
  uint32_t slice_size_ = 0;
  uint32_t slice_count_ = 0;
  uint32_t bitstream_size_ = 0;
};

class D3D11VideoDevice final : public ID3D11VideoDevice {
public:
  D3D11VideoDevice(ID3D11Device *device, obj_handle_t mtl_device, ResourceInitializer *initializer)
      : device_(device), mtl_device_(mtl_device), initializer_(initializer) {}

  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppvObject) final {
    return device_->QueryInterface(riid, ppvObject);
  }
  ULONG STDMETHODCALLTYPE AddRef() final { return device_->AddRef(); }
  ULONG STDMETHODCALLTYPE Release() final { return device_->Release(); }

  HRESULT STDMETHODCALLTYPE CreateVideoDecoder(
      const D3D11_VIDEO_DECODER_DESC *pVideoDesc, const D3D11_VIDEO_DECODER_CONFIG *pConfig,
      ID3D11VideoDecoder **ppDecoder
  ) final {
    if (!pVideoDesc || !pConfig || !ppDecoder)
      return E_INVALIDARG;
    *ppDecoder = nullptr;
    uint32_t codec = 0;
    if (!IsSupportedVideoDecoderProfile(pVideoDesc->Guid, &codec) || pVideoDesc->OutputFormat != DXGI_FORMAT_NV12)
      return E_INVALIDARG;

    obj_handle_t vt = WMTVideoDecoderCreate(mtl_device_, pVideoDesc->SampleWidth, pVideoDesc->SampleHeight, codec);
    if (!vt)
      return E_FAIL;

    *ppDecoder = ref(new D3D11VideoDecoder(device_, initializer_, *pVideoDesc, *pConfig, vt));
    return S_OK;
  }

  HRESULT STDMETHODCALLTYPE CreateVideoProcessor(
      ID3D11VideoProcessorEnumerator *pEnum, UINT RateConversionIndex, ID3D11VideoProcessor **ppVideoProcessor
  ) final {
    return E_NOTIMPL;
  }

  HRESULT STDMETHODCALLTYPE CreateAuthenticatedChannel(
      D3D11_AUTHENTICATED_CHANNEL_TYPE ChannelType, ID3D11AuthenticatedChannel **ppAuthenticatedChannel
  ) final {
    return E_NOTIMPL;
  }

  HRESULT STDMETHODCALLTYPE CreateCryptoSession(
      const GUID *pCryptoType, const GUID *pDecoderProfile, const GUID *pKeyExchangeType,
      ID3D11CryptoSession **ppCryptoSession
  ) final {
    return E_NOTIMPL;
  }

  HRESULT STDMETHODCALLTYPE CreateVideoDecoderOutputView(
      ID3D11Resource *pResource, const D3D11_VIDEO_DECODER_OUTPUT_VIEW_DESC *pDesc,
      ID3D11VideoDecoderOutputView **ppVDOVView
  ) final {
    if (!pResource || !pDesc)
      return E_INVALIDARG;
    if (pDesc->ViewDimension != D3D11_VDOV_DIMENSION_TEXTURE2D)
      return E_INVALIDARG;

    Com<ID3D11Texture2D> tex;
    if (FAILED(pResource->QueryInterface(IID_PPV_ARGS(&tex))))
      return E_INVALIDARG;

    D3D11_TEXTURE2D_DESC tex_desc{};
    tex->GetDesc(&tex_desc);
    if (tex_desc.Format != DXGI_FORMAT_NV12 || pDesc->Texture2D.ArraySlice >= tex_desc.ArraySize)
      return E_INVALIDARG;

    if (!ppVDOVView)
      return S_FALSE;

    *ppVDOVView = ref(new D3D11VideoDecoderOutputView(device_, tex.ptr(), *pDesc));
    return S_OK;
  }

  HRESULT STDMETHODCALLTYPE CreateVideoProcessorInputView(
      ID3D11Resource *pResource, ID3D11VideoProcessorEnumerator *pEnum,
      const D3D11_VIDEO_PROCESSOR_INPUT_VIEW_DESC *pDesc, ID3D11VideoProcessorInputView **ppVPIView
  ) final {
    return E_NOTIMPL;
  }

  HRESULT STDMETHODCALLTYPE CreateVideoProcessorOutputView(
      ID3D11Resource *pResource, ID3D11VideoProcessorEnumerator *pEnum,
      const D3D11_VIDEO_PROCESSOR_OUTPUT_VIEW_DESC *pDesc, ID3D11VideoProcessorOutputView **ppVPOView
  ) final {
    return E_NOTIMPL;
  }

  HRESULT STDMETHODCALLTYPE CreateVideoProcessorEnumerator(
      const D3D11_VIDEO_PROCESSOR_CONTENT_DESC *pDesc, ID3D11VideoProcessorEnumerator **ppEnum
  ) final {
    return E_NOTIMPL;
  }

  UINT STDMETHODCALLTYPE GetVideoDecoderProfileCount() final { return 2; }

  HRESULT STDMETHODCALLTYPE GetVideoDecoderProfile(UINT Index, GUID *pDecoderProfile) final {
    if (!pDecoderProfile)
      return E_POINTER;
    if (Index == 0) {
      *pDecoderProfile = kDecoderProfileH264VldNoFgt;
      return S_OK;
    }
    if (Index == 1) {
      *pDecoderProfile = kDecoderProfileHevcVldMain;
      return S_OK;
    }
    return E_INVALIDARG;
  }

  HRESULT STDMETHODCALLTYPE
  CheckVideoDecoderFormat(const GUID *pDecoderProfile, DXGI_FORMAT Format, WINBOOL *pSupported) final {
    if (!pDecoderProfile || !pSupported)
      return E_POINTER;
    *pSupported = (IsSupportedVideoDecoderProfile(*pDecoderProfile) && Format == DXGI_FORMAT_NV12) ? TRUE : FALSE;
    return S_OK;
  }

  HRESULT STDMETHODCALLTYPE GetVideoDecoderConfigCount(const D3D11_VIDEO_DECODER_DESC *pDesc, UINT *pCount) final {
    if (!pDesc || !pCount)
      return E_POINTER;
    *pCount = (IsSupportedVideoDecoderProfile(pDesc->Guid) && pDesc->OutputFormat == DXGI_FORMAT_NV12) ? 1 : 0;
    return S_OK;
  }

  HRESULT STDMETHODCALLTYPE
  GetVideoDecoderConfig(const D3D11_VIDEO_DECODER_DESC *pDesc, UINT Index, D3D11_VIDEO_DECODER_CONFIG *pConfig) final {
    if (!pDesc || !pConfig)
      return E_POINTER;
    if (Index != 0 || !IsSupportedVideoDecoderProfile(pDesc->Guid) || pDesc->OutputFormat != DXGI_FORMAT_NV12)
      return E_INVALIDARG;

    std::memset(pConfig, 0, sizeof(*pConfig));
    pConfig->guidConfigBitstreamEncryption = kDxvaNoEncrypt;
    pConfig->guidConfigMBcontrolEncryption = kDxvaNoEncrypt;
    pConfig->guidConfigResidDiffEncryption = kDxvaNoEncrypt;
    pConfig->ConfigBitstreamRaw = 2; /* DXVA_Slice_*_Short */
    pConfig->ConfigMinRenderTargetBuffCount = 4;
    return S_OK;
  }

  HRESULT STDMETHODCALLTYPE GetContentProtectionCaps(
      const GUID *pCryptoType, const GUID *pDecoderProfile, D3D11_VIDEO_CONTENT_PROTECTION_CAPS *pCaps
  ) final {
    if (!pCaps)
      return E_POINTER;
    std::memset(pCaps, 0, sizeof(*pCaps));
    return S_OK;
  }

  HRESULT STDMETHODCALLTYPE CheckCryptoKeyExchange(
      const GUID *pCryptoType, const GUID *pDecoderProfile, UINT Index, GUID *pKeyExchangeType
  ) final {
    return E_NOTIMPL;
  }

  HRESULT STDMETHODCALLTYPE SetPrivateData(REFGUID guid, UINT DataSize, const void *pData) final {
    return device_->SetPrivateData(guid, DataSize, pData);
  }

  HRESULT STDMETHODCALLTYPE SetPrivateDataInterface(REFGUID guid, const IUnknown *pData) final {
    return device_->SetPrivateDataInterface(guid, pData);
  }

private:
  ID3D11Device *device_;
  obj_handle_t mtl_device_;
  ResourceInitializer *initializer_;
};

} // namespace mullion
