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

/* D3D11_DECODER_PROFILE_VP9_VLD_PROFILE0: {463707f8-a1d0-4585-876d-83aa6d60b89e} */
inline constexpr GUID kDecoderProfileVp9VldProfile0 = {
    0x463707f8, 0xa1d0, 0x4585, {0x87, 0x6d, 0x83, 0xaa, 0x6d, 0x60, 0xb8, 0x9e}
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
  if (guid == kDecoderProfileVp9VldProfile0) {
    if (codec_out)
      *codec_out = 2;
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

  HRESULT SubmitBuffers1(UINT count, const D3D11_VIDEO_DECODER_BUFFER_DESC1 *descs) {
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
  uint32_t bitstream_size_ = 0;
};

inline bool IsSupportedVideoProcessorFormat(DXGI_FORMAT format) {
  switch (format) {
  case DXGI_FORMAT_NV12:
  case DXGI_FORMAT_B8G8R8A8_UNORM:
  case DXGI_FORMAT_B8G8R8X8_UNORM:
  case DXGI_FORMAT_R8G8B8A8_UNORM:
  case DXGI_FORMAT_R10G10B10A2_UNORM:
  case DXGI_FORMAT_R16G16B16A16_FLOAT:
    return true;
  default:
    return false;
  }
}

class D3D11VideoProcessorInputView final : public ComObject<ID3D11VideoProcessorInputView> {
public:
  D3D11VideoProcessorInputView(
      ID3D11Device *device, ID3D11Texture2D *texture, const D3D11_VIDEO_PROCESSOR_INPUT_VIEW_DESC &desc
  )
      : device_(device), texture_(texture), desc_(desc) {}

  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppvObject) final {
    if (!ppvObject)
      return E_POINTER;
    *ppvObject = nullptr;
    if (riid == __uuidof(IUnknown) || riid == __uuidof(ID3D11DeviceChild) || riid == __uuidof(ID3D11View) ||
        riid == __uuidof(ID3D11VideoProcessorInputView)) {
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
  void STDMETHODCALLTYPE GetDesc(D3D11_VIDEO_PROCESSOR_INPUT_VIEW_DESC *pDesc) final {
    if (pDesc)
      *pDesc = desc_;
  }

  ID3D11Texture2D *GetTexture() const { return texture_.ptr(); }
  UINT GetArraySlice() const { return desc_.Texture2D.ArraySlice; }

private:
  Com<ID3D11Device> device_;
  Com<ID3D11Texture2D> texture_;
  D3D11_VIDEO_PROCESSOR_INPUT_VIEW_DESC desc_;
  ComPrivateData private_data_;
};

class D3D11VideoProcessorOutputView final : public ComObject<ID3D11VideoProcessorOutputView> {
public:
  D3D11VideoProcessorOutputView(
      ID3D11Device *device, ID3D11Texture2D *texture, const D3D11_VIDEO_PROCESSOR_OUTPUT_VIEW_DESC &desc
  )
      : device_(device), texture_(texture), desc_(desc) {}

  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppvObject) final {
    if (!ppvObject)
      return E_POINTER;
    *ppvObject = nullptr;
    if (riid == __uuidof(IUnknown) || riid == __uuidof(ID3D11DeviceChild) || riid == __uuidof(ID3D11View) ||
        riid == __uuidof(ID3D11VideoProcessorOutputView)) {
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
  void STDMETHODCALLTYPE GetDesc(D3D11_VIDEO_PROCESSOR_OUTPUT_VIEW_DESC *pDesc) final {
    if (pDesc)
      *pDesc = desc_;
  }

  ID3D11Texture2D *GetTexture() const { return texture_.ptr(); }
  UINT GetArraySlice() const {
    return desc_.ViewDimension == D3D11_VPOV_DIMENSION_TEXTURE2DARRAY ? desc_.Texture2DArray.FirstArraySlice : 0;
  }

private:
  Com<ID3D11Device> device_;
  Com<ID3D11Texture2D> texture_;
  D3D11_VIDEO_PROCESSOR_OUTPUT_VIEW_DESC desc_;
  ComPrivateData private_data_;
};

class D3D11VideoProcessorEnumerator final : public ComObject<ID3D11VideoProcessorEnumerator1> {
public:
  D3D11VideoProcessorEnumerator(ID3D11Device *device, const D3D11_VIDEO_PROCESSOR_CONTENT_DESC &desc)
      : device_(device), desc_(desc) {}

  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppvObject) final {
    if (!ppvObject)
      return E_POINTER;
    *ppvObject = nullptr;
    if (riid == __uuidof(IUnknown) || riid == __uuidof(ID3D11DeviceChild) ||
        riid == __uuidof(ID3D11VideoProcessorEnumerator) || riid == __uuidof(ID3D11VideoProcessorEnumerator1)) {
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

  HRESULT STDMETHODCALLTYPE GetVideoProcessorContentDesc(D3D11_VIDEO_PROCESSOR_CONTENT_DESC *pContentDesc) final {
    if (!pContentDesc)
      return E_POINTER;
    *pContentDesc = desc_;
    return S_OK;
  }

  HRESULT STDMETHODCALLTYPE CheckVideoProcessorFormat(DXGI_FORMAT Format, UINT *pFlags) final {
    if (!pFlags)
      return E_POINTER;
    if (IsSupportedVideoProcessorFormat(Format)) {
      *pFlags = D3D11_VIDEO_PROCESSOR_FORMAT_SUPPORT_INPUT | D3D11_VIDEO_PROCESSOR_FORMAT_SUPPORT_OUTPUT;
    } else {
      *pFlags = 0;
    }
    return S_OK;
  }

  HRESULT STDMETHODCALLTYPE GetVideoProcessorCaps(D3D11_VIDEO_PROCESSOR_CAPS *pCaps) final {
    if (!pCaps)
      return E_POINTER;
    std::memset(pCaps, 0, sizeof(*pCaps));
    pCaps->RateConversionCapsCount = 1;
    pCaps->MaxInputStreams = 1;
    pCaps->MaxStreamStates = 1;
    return S_OK;
  }

  HRESULT STDMETHODCALLTYPE
  GetVideoProcessorRateConversionCaps(UINT TypeIndex, D3D11_VIDEO_PROCESSOR_RATE_CONVERSION_CAPS *pCaps) final {
    if (!pCaps)
      return E_POINTER;
    if (TypeIndex != 0)
      return E_INVALIDARG;
    std::memset(pCaps, 0, sizeof(*pCaps));
    return S_OK;
  }

  HRESULT STDMETHODCALLTYPE
  GetVideoProcessorCustomRate(UINT TypeIndex, UINT CustomRateIndex, D3D11_VIDEO_PROCESSOR_CUSTOM_RATE *pRate) final {
    (void)TypeIndex;
    (void)CustomRateIndex;
    (void)pRate;
    return E_INVALIDARG;
  }

  HRESULT STDMETHODCALLTYPE
  GetVideoProcessorFilterRange(D3D11_VIDEO_PROCESSOR_FILTER Filter, D3D11_VIDEO_PROCESSOR_FILTER_RANGE *pRange) final {
    (void)Filter;
    if (!pRange)
      return E_POINTER;
    std::memset(pRange, 0, sizeof(*pRange));
    return E_NOTIMPL;
  }

  HRESULT STDMETHODCALLTYPE CheckVideoProcessorFormatConversion(
      DXGI_FORMAT input_format, DXGI_COLOR_SPACE_TYPE input_colour_space, DXGI_FORMAT output_format,
      DXGI_COLOR_SPACE_TYPE output_colour_space, WINBOOL *supported
  ) final {
    (void)input_colour_space;
    (void)output_colour_space;
    if (!supported)
      return E_POINTER;
    bool ok = IsSupportedVideoProcessorFormat(input_format) && IsSupportedVideoProcessorFormat(output_format) &&
              !(output_format == DXGI_FORMAT_NV12 && input_format != DXGI_FORMAT_NV12);
    *supported = ok ? TRUE : FALSE;
    return S_OK;
  }

  const D3D11_VIDEO_PROCESSOR_CONTENT_DESC &ContentDesc() const { return desc_; }

private:
  Com<ID3D11Device> device_;
  D3D11_VIDEO_PROCESSOR_CONTENT_DESC desc_;
  ComPrivateData private_data_;
};

class D3D11VideoProcessor final : public ComObject<ID3D11VideoProcessor> {
public:
  D3D11VideoProcessor(
      ID3D11Device *device, obj_handle_t mtl_device, ResourceInitializer *initializer,
      const D3D11_VIDEO_PROCESSOR_CONTENT_DESC &desc
  )
      : device_(device), mtl_device_(mtl_device), initializer_(initializer), desc_(desc) {}

  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppvObject) final {
    if (!ppvObject)
      return E_POINTER;
    *ppvObject = nullptr;
    if (riid == __uuidof(IUnknown) || riid == __uuidof(ID3D11DeviceChild) || riid == __uuidof(ID3D11VideoProcessor)) {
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

  void STDMETHODCALLTYPE GetContentDesc(D3D11_VIDEO_PROCESSOR_CONTENT_DESC *pDesc) final {
    if (pDesc)
      *pDesc = desc_;
  }
  void STDMETHODCALLTYPE GetRateConversionCaps(D3D11_VIDEO_PROCESSOR_RATE_CONVERSION_CAPS *pCaps) final {
    if (pCaps)
      std::memset(pCaps, 0, sizeof(*pCaps));
  }

  void SetStreamColorSpace(const D3D11_VIDEO_PROCESSOR_COLOR_SPACE &cs) {
    stream_cs_ = cs;
    bt709_ = (cs.YCbCr_Matrix != 0);
    full_range_ = (cs.Nominal_Range == 2);
  }
  void SetStreamColorSpace1(DXGI_COLOR_SPACE_TYPE cs) {
    stream_cs1_ = cs;
    switch (cs) {
    case DXGI_COLOR_SPACE_YCBCR_FULL_G22_LEFT_P601:
    case DXGI_COLOR_SPACE_YCBCR_FULL_G22_NONE_P709_X601:
      bt709_ = false;
      full_range_ = true;
      break;
    case DXGI_COLOR_SPACE_YCBCR_STUDIO_G22_LEFT_P601:
      bt709_ = false;
      full_range_ = false;
      break;
    case DXGI_COLOR_SPACE_YCBCR_FULL_G22_LEFT_P709:
      bt709_ = true;
      full_range_ = true;
      break;
    default:
      bt709_ = true;
      full_range_ = false;
      break;
    }
  }
  void SetOutputColorSpace(const D3D11_VIDEO_PROCESSOR_COLOR_SPACE &cs) { output_cs_ = cs; }
  void SetOutputColorSpace1(DXGI_COLOR_SPACE_TYPE cs) { output_cs1_ = cs; }
  void SetStreamSourceRect(bool enable, const RECT *rect) {
    has_src_rect_ = enable && rect != nullptr;
    if (has_src_rect_)
      src_rect_ = *rect;
  }
  void SetStreamDestRect(bool enable, const RECT *rect) {
    has_dst_rect_ = enable && rect != nullptr;
    if (has_dst_rect_)
      dst_rect_ = *rect;
  }
  void SetOutputTargetRect(bool enable, const RECT *rect) {
    has_target_rect_ = enable && rect != nullptr;
    if (has_target_rect_)
      target_rect_ = *rect;
  }

  D3D11_VIDEO_PROCESSOR_COLOR_SPACE StreamColorSpace() const { return stream_cs_; }
  D3D11_VIDEO_PROCESSOR_COLOR_SPACE OutputColorSpace() const { return output_cs_; }
  DXGI_COLOR_SPACE_TYPE StreamColorSpace1() const { return stream_cs1_; }
  DXGI_COLOR_SPACE_TYPE OutputColorSpace1() const { return output_cs1_; }
  void GetOutputTargetRect(WINBOOL *enabled, RECT *rect) const {
    if (enabled)
      *enabled = has_target_rect_ ? TRUE : FALSE;
    if (rect)
      *rect = has_target_rect_ ? target_rect_ : RECT{};
  }
  void GetStreamSourceRect(WINBOOL *enabled, RECT *rect) const {
    if (enabled)
      *enabled = has_src_rect_ ? TRUE : FALSE;
    if (rect)
      *rect = has_src_rect_ ? src_rect_ : RECT{};
  }
  void GetStreamDestRect(WINBOOL *enabled, RECT *rect) const {
    if (enabled)
      *enabled = has_dst_rect_ ? TRUE : FALSE;
    if (rect)
      *rect = has_dst_rect_ ? dst_rect_ : RECT{};
  }

  HRESULT Blt(
      ID3D11DeviceContext *context, D3D11VideoProcessorOutputView *out_view, UINT stream_count,
      const D3D11_VIDEO_PROCESSOR_STREAM *streams
  ) {
    if (!out_view || !streams || stream_count == 0)
      return E_INVALIDARG;

    ID3D11Texture2D *dst_tex = out_view->GetTexture();
    if (!dst_tex)
      return E_INVALIDARG;
    auto dst_mtl = GetTexture(dst_tex);
    if (!dst_mtl || !dst_mtl->current())
      return E_FAIL;

    if (initializer_) {
      if (uint64_t seq = initializer_->flushToWait())
        initializer_->wait(seq);
    }
    if (context)
      context->Flush();

    obj_handle_t dst_y = dst_mtl->current()->texture().handle;
    obj_handle_t dst_uv = (dst_mtl->chroma && dst_mtl->chroma->current()) ? dst_mtl->chroma->current()->texture().handle : 0;

    D3D11_TEXTURE2D_DESC dst_desc{};
    dst_tex->GetDesc(&dst_desc);

    for (UINT i = 0; i < stream_count; i++) {
      if (!streams[i].Enable || !streams[i].pInputSurface)
        continue;
      auto *in_view = static_cast<D3D11VideoProcessorInputView *>(streams[i].pInputSurface);
      ID3D11Texture2D *src_tex = in_view->GetTexture();
      if (!src_tex)
        continue;
      auto src_mtl = GetTexture(src_tex);
      if (!src_mtl || !src_mtl->current())
        return E_FAIL;

      obj_handle_t src_y = src_mtl->current()->texture().handle;
      obj_handle_t src_uv =
          (src_mtl->chroma && src_mtl->chroma->current()) ? src_mtl->chroma->current()->texture().handle : 0;

      D3D11_TEXTURE2D_DESC src_desc{};
      src_tex->GetDesc(&src_desc);

      auto clamp_rect = [](const RECT &r, uint32_t &x, uint32_t &y, uint32_t &w, uint32_t &h) {
        if (r.right <= r.left || r.bottom <= r.top)
          return;
        LONG left = r.left > 0 ? r.left : 0;
        LONG top = r.top > 0 ? r.top : 0;
        if (r.right <= left || r.bottom <= top)
          return;
        x = static_cast<uint32_t>(left);
        y = static_cast<uint32_t>(top);
        w = static_cast<uint32_t>(r.right - left);
        h = static_cast<uint32_t>(r.bottom - top);
      };

      uint32_t sx = 0, sy = 0, sw = src_desc.Width, sh = src_desc.Height;
      if (has_src_rect_)
        clamp_rect(src_rect_, sx, sy, sw, sh);

      uint32_t dx = 0, dy = 0, dw = dst_desc.Width, dh = dst_desc.Height;
      if (has_dst_rect_)
        clamp_rect(dst_rect_, dx, dy, dw, dh);
      else if (has_target_rect_)
        clamp_rect(target_rect_, dx, dy, dw, dh);

      uint32_t flags = (bt709_ ? 1u : 0u) | (full_range_ ? 2u : 0u);
      int32_t rc = WMTVideoProcessorBlt(
          mtl_device_, src_y, src_uv, in_view->GetArraySlice(), dst_y, dst_uv, out_view->GetArraySlice(), sx, sy, sw,
          sh, dx, dy, dw, dh, flags
      );
      if (rc != 0) {
        WARN("D3D11VideoProcessor::Blt failed (status ", rc, ")");
        return E_FAIL;
      }
    }
    return S_OK;
  }

private:
  Com<ID3D11Device> device_;
  obj_handle_t mtl_device_ = 0;
  ResourceInitializer *initializer_ = nullptr;
  D3D11_VIDEO_PROCESSOR_CONTENT_DESC desc_;
  ComPrivateData private_data_;

  D3D11_VIDEO_PROCESSOR_COLOR_SPACE stream_cs_{};
  D3D11_VIDEO_PROCESSOR_COLOR_SPACE output_cs_{};
  DXGI_COLOR_SPACE_TYPE stream_cs1_ = DXGI_COLOR_SPACE_YCBCR_STUDIO_G22_LEFT_P709;
  DXGI_COLOR_SPACE_TYPE output_cs1_ = DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709;
  bool bt709_ = true;
  bool full_range_ = false;

  bool has_src_rect_ = false;
  RECT src_rect_{};
  bool has_dst_rect_ = false;
  RECT dst_rect_{};
  bool has_target_rect_ = false;
  RECT target_rect_{};
};

class D3D11VideoDevice final : public ID3D11VideoDevice1 {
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
    if (!pEnum || !ppVideoProcessor || RateConversionIndex != 0)
      return E_INVALIDARG;
    D3D11_VIDEO_PROCESSOR_CONTENT_DESC desc{};
    if (FAILED(pEnum->GetVideoProcessorContentDesc(&desc)))
      return E_INVALIDARG;
    *ppVideoProcessor = ref(new D3D11VideoProcessor(device_, mtl_device_, initializer_, desc));
    return S_OK;
  }

  HRESULT STDMETHODCALLTYPE CreateAuthenticatedChannel(
      D3D11_AUTHENTICATED_CHANNEL_TYPE ChannelType, ID3D11AuthenticatedChannel **ppAuthenticatedChannel
  ) final {
    (void)ChannelType;
    (void)ppAuthenticatedChannel;
    return E_NOTIMPL;
  }

  HRESULT STDMETHODCALLTYPE CreateCryptoSession(
      const GUID *pCryptoType, const GUID *pDecoderProfile, const GUID *pKeyExchangeType,
      ID3D11CryptoSession **ppCryptoSession
  ) final {
    (void)pCryptoType;
    (void)pDecoderProfile;
    (void)pKeyExchangeType;
    (void)ppCryptoSession;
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
    if (!pResource || !pEnum || !pDesc)
      return E_INVALIDARG;
    if (pDesc->ViewDimension != D3D11_VPIV_DIMENSION_TEXTURE2D)
      return E_INVALIDARG;

    Com<ID3D11Texture2D> tex;
    if (FAILED(pResource->QueryInterface(IID_PPV_ARGS(&tex))))
      return E_INVALIDARG;

    D3D11_TEXTURE2D_DESC tex_desc{};
    tex->GetDesc(&tex_desc);
    if (!IsSupportedVideoProcessorFormat(tex_desc.Format) || pDesc->Texture2D.ArraySlice >= tex_desc.ArraySize)
      return E_INVALIDARG;

    if (!ppVPIView)
      return S_FALSE;

    *ppVPIView = ref(new D3D11VideoProcessorInputView(device_, tex.ptr(), *pDesc));
    return S_OK;
  }

  HRESULT STDMETHODCALLTYPE CreateVideoProcessorOutputView(
      ID3D11Resource *pResource, ID3D11VideoProcessorEnumerator *pEnum,
      const D3D11_VIDEO_PROCESSOR_OUTPUT_VIEW_DESC *pDesc, ID3D11VideoProcessorOutputView **ppVPOView
  ) final {
    if (!pResource || !pEnum || !pDesc)
      return E_INVALIDARG;
    if (pDesc->ViewDimension != D3D11_VPOV_DIMENSION_TEXTURE2D &&
        pDesc->ViewDimension != D3D11_VPOV_DIMENSION_TEXTURE2DARRAY)
      return E_INVALIDARG;

    Com<ID3D11Texture2D> tex;
    if (FAILED(pResource->QueryInterface(IID_PPV_ARGS(&tex))))
      return E_INVALIDARG;

    D3D11_TEXTURE2D_DESC tex_desc{};
    tex->GetDesc(&tex_desc);
    if (!IsSupportedVideoProcessorFormat(tex_desc.Format))
      return E_INVALIDARG;
    if (pDesc->ViewDimension == D3D11_VPOV_DIMENSION_TEXTURE2DARRAY &&
        pDesc->Texture2DArray.FirstArraySlice >= tex_desc.ArraySize)
      return E_INVALIDARG;

    if (!ppVPOView)
      return S_FALSE;

    *ppVPOView = ref(new D3D11VideoProcessorOutputView(device_, tex.ptr(), *pDesc));
    return S_OK;
  }

  HRESULT STDMETHODCALLTYPE CreateVideoProcessorEnumerator(
      const D3D11_VIDEO_PROCESSOR_CONTENT_DESC *pDesc, ID3D11VideoProcessorEnumerator **ppEnum
  ) final {
    if (!pDesc || !ppEnum)
      return E_INVALIDARG;
    *ppEnum = ref(new D3D11VideoProcessorEnumerator(device_, *pDesc));
    return S_OK;
  }

  UINT STDMETHODCALLTYPE GetVideoDecoderProfileCount() final { return 3; }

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
    if (Index == 2) {
      *pDecoderProfile = kDecoderProfileVp9VldProfile0;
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
    (void)pCryptoType;
    (void)pDecoderProfile;
    if (!pCaps)
      return E_POINTER;
    std::memset(pCaps, 0, sizeof(*pCaps));
    return S_OK;
  }

  HRESULT STDMETHODCALLTYPE CheckCryptoKeyExchange(
      const GUID *pCryptoType, const GUID *pDecoderProfile, UINT Index, GUID *pKeyExchangeType
  ) final {
    (void)pCryptoType;
    (void)pDecoderProfile;
    (void)Index;
    (void)pKeyExchangeType;
    return E_NOTIMPL;
  }

  HRESULT STDMETHODCALLTYPE SetPrivateData(REFGUID guid, UINT DataSize, const void *pData) final {
    return device_->SetPrivateData(guid, DataSize, pData);
  }

  HRESULT STDMETHODCALLTYPE SetPrivateDataInterface(REFGUID guid, const IUnknown *pData) final {
    return device_->SetPrivateDataInterface(guid, pData);
  }

  /* ID3D11VideoDevice1 */
  HRESULT STDMETHODCALLTYPE GetCryptoSessionPrivateDataSize(
      const GUID *crypto_type, const GUID *decoder_profile, const GUID *key_exchange_type, UINT *input_size,
      UINT *output_size
  ) final {
    (void)crypto_type;
    (void)decoder_profile;
    (void)key_exchange_type;
    if (input_size)
      *input_size = 0;
    if (output_size)
      *output_size = 0;
    return E_NOTIMPL;
  }

  HRESULT STDMETHODCALLTYPE GetVideoDecoderCaps(
      const GUID *decoder_profile, UINT sample_width, UINT sample_height, const DXGI_RATIONAL *framerate, UINT bitrate,
      const GUID *crypto_type, UINT *decoder_caps
  ) final {
    (void)sample_width;
    (void)sample_height;
    (void)framerate;
    (void)bitrate;
    (void)crypto_type;
    if (!decoder_profile || !decoder_caps)
      return E_POINTER;
    *decoder_caps = IsSupportedVideoDecoderProfile(*decoder_profile) ? 0 : D3D11_VIDEO_DECODER_CAPS_UNSUPPORTED;
    return S_OK;
  }

  HRESULT STDMETHODCALLTYPE CheckVideoDecoderDownsampling(
      const D3D11_VIDEO_DECODER_DESC *input_desc, DXGI_COLOR_SPACE_TYPE input_colour_space,
      const D3D11_VIDEO_DECODER_CONFIG *input_config, const DXGI_RATIONAL *framerate,
      const D3D11_VIDEO_SAMPLE_DESC *output_desc, WINBOOL *supported, WINBOOL *real_time_hint
  ) final {
    (void)input_desc;
    (void)input_colour_space;
    (void)input_config;
    (void)framerate;
    (void)output_desc;
    if (supported)
      *supported = FALSE;
    if (real_time_hint)
      *real_time_hint = FALSE;
    return S_OK;
  }

  HRESULT STDMETHODCALLTYPE RecommendVideoDecoderDownsampleParameters(
      const D3D11_VIDEO_DECODER_DESC *input_desc, DXGI_COLOR_SPACE_TYPE input_colour_space,
      const D3D11_VIDEO_DECODER_CONFIG *input_config, const DXGI_RATIONAL *framerate,
      D3D11_VIDEO_SAMPLE_DESC *recommended_output_desc
  ) final {
    (void)input_desc;
    (void)input_colour_space;
    (void)input_config;
    (void)framerate;
    (void)recommended_output_desc;
    return E_NOTIMPL;
  }

private:
  ID3D11Device *device_;
  obj_handle_t mtl_device_;
  ResourceInitializer *initializer_;
};

} // namespace mullion
