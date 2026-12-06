#pragma once

#include "d3d11_4.h"
#include "d3d11_video.hpp"
#include "log/log.hpp"

namespace mullion {

// Immediate context's ID3D11VideoContext1: shares device, private data, and COM identity with the context.
class D3D11VideoContext : public ID3D11VideoContext1 {
public:
  explicit D3D11VideoContext(ID3D11DeviceContext *context) : context_(context) {}

  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppvObject) final {
    return context_->QueryInterface(riid, ppvObject);
  }
  ULONG STDMETHODCALLTYPE AddRef() final { return context_->AddRef(); }
  ULONG STDMETHODCALLTYPE Release() final { return context_->Release(); }

  void STDMETHODCALLTYPE GetDevice(ID3D11Device **ppDevice) final { context_->GetDevice(ppDevice); }
  HRESULT STDMETHODCALLTYPE GetPrivateData(REFGUID guid, UINT *pDataSize, void *pData) final {
    return context_->GetPrivateData(guid, pDataSize, pData);
  }
  HRESULT STDMETHODCALLTYPE SetPrivateData(REFGUID guid, UINT DataSize, const void *pData) final {
    return context_->SetPrivateData(guid, DataSize, pData);
  }
  HRESULT STDMETHODCALLTYPE SetPrivateDataInterface(REFGUID guid, const IUnknown *pData) final {
    return context_->SetPrivateDataInterface(guid, pData);
  }

  HRESULT STDMETHODCALLTYPE
  GetDecoderBuffer(ID3D11VideoDecoder *decoder, D3D11_VIDEO_DECODER_BUFFER_TYPE type, UINT *buffer_size, void **buffer) final {
    auto *dec = static_cast<D3D11VideoDecoder *>(decoder);
    if (!dec)
      return E_INVALIDARG;
    return dec->GetBuffer(type, buffer_size, buffer);
  }

  HRESULT STDMETHODCALLTYPE
  ReleaseDecoderBuffer(ID3D11VideoDecoder *decoder, D3D11_VIDEO_DECODER_BUFFER_TYPE type) final {
    (void)type;
    return decoder ? S_OK : E_INVALIDARG;
  }

  HRESULT STDMETHODCALLTYPE
  DecoderBeginFrame(ID3D11VideoDecoder *decoder, ID3D11VideoDecoderOutputView *view, UINT key_size, const void *key) final {
    (void)key_size;
    (void)key;
    auto *dec = static_cast<D3D11VideoDecoder *>(decoder);
    auto *out_view = static_cast<D3D11VideoDecoderOutputView *>(view);
    if (!dec || !out_view)
      return E_INVALIDARG;
    return dec->BeginFrame(out_view);
  }

  HRESULT STDMETHODCALLTYPE
  DecoderEndFrame(ID3D11VideoDecoder *decoder) final {
    auto *dec = static_cast<D3D11VideoDecoder *>(decoder);
    if (!dec)
      return E_INVALIDARG;
    return dec->EndFrame(context_);
  }

  HRESULT STDMETHODCALLTYPE
  SubmitDecoderBuffers(ID3D11VideoDecoder *decoder, UINT buffers_count, const D3D11_VIDEO_DECODER_BUFFER_DESC *buffer_desc) final {
    auto *dec = static_cast<D3D11VideoDecoder *>(decoder);
    if (!dec)
      return E_INVALIDARG;
    return dec->SubmitBuffers(buffers_count, buffer_desc);
  }

  HRESULT STDMETHODCALLTYPE
  DecoderExtension(ID3D11VideoDecoder *decoder, const D3D11_VIDEO_DECODER_EXTENSION *extension) final {
    WARN("D3D11VideoContext::DecoderExtension: video is not implemented");
    return E_NOTIMPL;
  }

  void STDMETHODCALLTYPE
  VideoProcessorSetOutputTargetRect(ID3D11VideoProcessor *processor, WINBOOL enable, const RECT *rect) final {
    if (auto *vp = static_cast<D3D11VideoProcessor *>(processor))
      vp->SetOutputTargetRect(enable != FALSE, rect);
  }

  void STDMETHODCALLTYPE
  VideoProcessorSetOutputBackgroundColor(ID3D11VideoProcessor *processor, WINBOOL y_cb_cr, const D3D11_VIDEO_COLOR *color) final {
    (void)processor;
    (void)y_cb_cr;
    (void)color;
  }

  void STDMETHODCALLTYPE
  VideoProcessorSetOutputColorSpace(ID3D11VideoProcessor *processor, const D3D11_VIDEO_PROCESSOR_COLOR_SPACE *color_space) final {
    if (auto *vp = static_cast<D3D11VideoProcessor *>(processor); vp && color_space)
      vp->SetOutputColorSpace(*color_space);
  }

  void STDMETHODCALLTYPE
  VideoProcessorSetOutputAlphaFillMode(ID3D11VideoProcessor *processor, D3D11_VIDEO_PROCESSOR_ALPHA_FILL_MODE alpha_fill_mode, UINT stream_idx) final {
    (void)processor;
    (void)alpha_fill_mode;
    (void)stream_idx;
  }

  void STDMETHODCALLTYPE
  VideoProcessorSetOutputConstriction(ID3D11VideoProcessor *processor, WINBOOL enable, SIZE size) final {
    (void)processor;
    (void)enable;
    (void)size;
  }

  void STDMETHODCALLTYPE
  VideoProcessorSetOutputStereoMode(ID3D11VideoProcessor *processor, WINBOOL enable) final {
    (void)processor;
    (void)enable;
  }

  HRESULT STDMETHODCALLTYPE
  VideoProcessorSetOutputExtension(ID3D11VideoProcessor *processor, const GUID *guid, UINT data_size, void *data) final {
    (void)processor;
    (void)guid;
    (void)data_size;
    (void)data;
    return E_NOTIMPL;
  }

  void STDMETHODCALLTYPE
  VideoProcessorGetOutputTargetRect(ID3D11VideoProcessor *processor, WINBOOL *enabled, RECT *rect) final {
    if (auto *vp = static_cast<D3D11VideoProcessor *>(processor)) {
      vp->GetOutputTargetRect(enabled, rect);
      return;
    }
    if (enabled)
      *enabled = FALSE;
    if (rect)
      std::memset(rect, 0, sizeof(*rect));
  }

  void STDMETHODCALLTYPE
  VideoProcessorGetOutputBackgroundColor(ID3D11VideoProcessor *processor, WINBOOL *y_cb_cr, D3D11_VIDEO_COLOR *color) final {
    (void)processor;
    if (y_cb_cr)
      *y_cb_cr = FALSE;
    if (color)
      std::memset(color, 0, sizeof(*color));
  }

  void STDMETHODCALLTYPE
  VideoProcessorGetOutputColorSpace(ID3D11VideoProcessor *processor, D3D11_VIDEO_PROCESSOR_COLOR_SPACE *color_space) final {
    if (auto *vp = static_cast<D3D11VideoProcessor *>(processor); vp && color_space)
      *color_space = vp->OutputColorSpace();
  }

  void STDMETHODCALLTYPE
  VideoProcessorGetOutputAlphaFillMode(ID3D11VideoProcessor *processor, D3D11_VIDEO_PROCESSOR_ALPHA_FILL_MODE *alpha_fill_mode, UINT *stream_idx) final {
    (void)processor;
    if (alpha_fill_mode)
      *alpha_fill_mode = D3D11_VIDEO_PROCESSOR_ALPHA_FILL_MODE_OPAQUE;
    if (stream_idx)
      *stream_idx = 0;
  }

  void STDMETHODCALLTYPE
  VideoProcessorGetOutputConstriction(ID3D11VideoProcessor *processor, WINBOOL *enabled, SIZE *size) final {
    (void)processor;
    if (enabled)
      *enabled = FALSE;
    if (size)
      *size = {0, 0};
  }

  void STDMETHODCALLTYPE
  VideoProcessorGetOutputStereoMode(ID3D11VideoProcessor *processor, WINBOOL *enabled) final {
    (void)processor;
    if (enabled)
      *enabled = FALSE;
  }

  HRESULT STDMETHODCALLTYPE
  VideoProcessorGetOutputExtension(ID3D11VideoProcessor *processor, const GUID *guid, UINT data_size, void *data) final {
    (void)processor;
    (void)guid;
    (void)data_size;
    (void)data;
    return E_NOTIMPL;
  }

  void STDMETHODCALLTYPE
  VideoProcessorSetStreamFrameFormat(ID3D11VideoProcessor *processor, UINT stream_idx, D3D11_VIDEO_FRAME_FORMAT format) final {
    (void)processor;
    (void)stream_idx;
    (void)format;
  }

  void STDMETHODCALLTYPE
  VideoProcessorSetStreamColorSpace(ID3D11VideoProcessor *processor, UINT stream_idx, const D3D11_VIDEO_PROCESSOR_COLOR_SPACE *color_space) final {
    (void)stream_idx;
    if (auto *vp = static_cast<D3D11VideoProcessor *>(processor); vp && color_space)
      vp->SetStreamColorSpace(*color_space);
  }

  void STDMETHODCALLTYPE
  VideoProcessorSetStreamOutputRate(ID3D11VideoProcessor *processor, UINT stream_idx, D3D11_VIDEO_PROCESSOR_OUTPUT_RATE rate, WINBOOL repeat, const DXGI_RATIONAL *custom_rate) final {
    (void)processor;
    (void)stream_idx;
    (void)rate;
    (void)repeat;
    (void)custom_rate;
  }

  void STDMETHODCALLTYPE
  VideoProcessorSetStreamSourceRect(ID3D11VideoProcessor *processor, UINT stream_idx, WINBOOL enable, const RECT *rect) final {
    (void)stream_idx;
    if (auto *vp = static_cast<D3D11VideoProcessor *>(processor))
      vp->SetStreamSourceRect(enable != FALSE, rect);
  }

  void STDMETHODCALLTYPE
  VideoProcessorSetStreamDestRect(ID3D11VideoProcessor *processor, UINT stream_idx, WINBOOL enable, const RECT *rect) final {
    (void)stream_idx;
    if (auto *vp = static_cast<D3D11VideoProcessor *>(processor))
      vp->SetStreamDestRect(enable != FALSE, rect);
  }

  void STDMETHODCALLTYPE
  VideoProcessorSetStreamAlpha(ID3D11VideoProcessor *processor, UINT stream_idx, WINBOOL enable, float alpha) final {
    (void)processor;
    (void)stream_idx;
    (void)enable;
    (void)alpha;
  }

  void STDMETHODCALLTYPE
  VideoProcessorSetStreamPalette(ID3D11VideoProcessor *processor, UINT stream_idx, UINT entry_count, const UINT *entries) final {
    WARN("D3D11VideoContext::VideoProcessorSetStreamPalette: video is not implemented");
  }

  void STDMETHODCALLTYPE
  VideoProcessorSetStreamPixelAspectRatio(ID3D11VideoProcessor *processor, UINT stream_idx, WINBOOL enable, const DXGI_RATIONAL *src_aspect_ratio, const DXGI_RATIONAL *dst_aspect_ratio) final {
    WARN("D3D11VideoContext::VideoProcessorSetStreamPixelAspectRatio: video is not implemented");
  }

  void STDMETHODCALLTYPE
  VideoProcessorSetStreamLumaKey(ID3D11VideoProcessor *processor, UINT stream_idx, WINBOOL enable, float lower, float upper) final {
    WARN("D3D11VideoContext::VideoProcessorSetStreamLumaKey: video is not implemented");
  }

  void STDMETHODCALLTYPE
  VideoProcessorSetStreamStereoFormat(ID3D11VideoProcessor *processor, UINT stream_idx, WINBOOL enable, D3D11_VIDEO_PROCESSOR_STEREO_FORMAT format, WINBOOL left_view_frame0, WINBOOL base_view_frame0, D3D11_VIDEO_PROCESSOR_STEREO_FLIP_MODE flip_mode, int mono_offset) final {
    WARN("D3D11VideoContext::VideoProcessorSetStreamStereoFormat: video is not implemented");
  }

  void STDMETHODCALLTYPE
  VideoProcessorSetStreamAutoProcessingMode(ID3D11VideoProcessor *processor, UINT stream_idx, WINBOOL enable) final {
    (void)processor;
    (void)stream_idx;
    (void)enable;
  }

  void STDMETHODCALLTYPE
  VideoProcessorSetStreamFilter(ID3D11VideoProcessor *processor, UINT stream_idx, D3D11_VIDEO_PROCESSOR_FILTER filter, WINBOOL enable, int level) final {
    WARN("D3D11VideoContext::VideoProcessorSetStreamFilter: video is not implemented");
  }

  HRESULT STDMETHODCALLTYPE
  VideoProcessorSetStreamExtension(ID3D11VideoProcessor *processor, UINT stream_idx, const GUID *guid, UINT data_size, void *data) final {
    WARN("D3D11VideoContext::VideoProcessorSetStreamExtension: video is not implemented");
    return E_NOTIMPL;
  }

  void STDMETHODCALLTYPE
  VideoProcessorGetStreamFrameFormat(ID3D11VideoProcessor *processor, UINT stream_idx, D3D11_VIDEO_FRAME_FORMAT *format) final {
    WARN("D3D11VideoContext::VideoProcessorGetStreamFrameFormat: video is not implemented");
  }

  void STDMETHODCALLTYPE
  VideoProcessorGetStreamColorSpace(ID3D11VideoProcessor *processor, UINT stream_idx, D3D11_VIDEO_PROCESSOR_COLOR_SPACE *color_space) final {
    (void)stream_idx;
    if (auto *vp = static_cast<D3D11VideoProcessor *>(processor); vp && color_space)
      *color_space = vp->StreamColorSpace();
  }

  void STDMETHODCALLTYPE
  VideoProcessorGetStreamOutputRate(ID3D11VideoProcessor *processor, UINT stream_idx, D3D11_VIDEO_PROCESSOR_OUTPUT_RATE *rate, WINBOOL *repeat, DXGI_RATIONAL *custom_rate) final {
    WARN("D3D11VideoContext::VideoProcessorGetStreamOutputRate: video is not implemented");
  }

  void STDMETHODCALLTYPE
  VideoProcessorGetStreamSourceRect(ID3D11VideoProcessor *processor, UINT stream_idx, WINBOOL *enabled, RECT *rect) final {
    (void)stream_idx;
    if (auto *vp = static_cast<D3D11VideoProcessor *>(processor)) {
      vp->GetStreamSourceRect(enabled, rect);
      return;
    }
    if (enabled)
      *enabled = FALSE;
    if (rect)
      std::memset(rect, 0, sizeof(*rect));
  }

  void STDMETHODCALLTYPE
  VideoProcessorGetStreamDestRect(ID3D11VideoProcessor *processor, UINT stream_idx, WINBOOL *enabled, RECT *rect) final {
    (void)stream_idx;
    if (auto *vp = static_cast<D3D11VideoProcessor *>(processor)) {
      vp->GetStreamDestRect(enabled, rect);
      return;
    }
    if (enabled)
      *enabled = FALSE;
    if (rect)
      std::memset(rect, 0, sizeof(*rect));
  }

  void STDMETHODCALLTYPE
  VideoProcessorGetStreamAlpha(ID3D11VideoProcessor *processor, UINT stream_idx, WINBOOL *enabled, float *alpha) final {
    WARN("D3D11VideoContext::VideoProcessorGetStreamAlpha: video is not implemented");
  }

  void STDMETHODCALLTYPE
  VideoProcessorGetStreamPalette(ID3D11VideoProcessor *processor, UINT stream_idx, UINT entry_count, UINT *entries) final {
    WARN("D3D11VideoContext::VideoProcessorGetStreamPalette: video is not implemented");
  }

  void STDMETHODCALLTYPE
  VideoProcessorGetStreamPixelAspectRatio(ID3D11VideoProcessor *processor, UINT stream_idx, WINBOOL *enabled, DXGI_RATIONAL *src_aspect_ratio, DXGI_RATIONAL *dst_aspect_ratio) final {
    WARN("D3D11VideoContext::VideoProcessorGetStreamPixelAspectRatio: video is not implemented");
  }

  void STDMETHODCALLTYPE
  VideoProcessorGetStreamLumaKey(ID3D11VideoProcessor *processor, UINT stream_idx, WINBOOL *enabled, float *lower, float *upper) final {
    WARN("D3D11VideoContext::VideoProcessorGetStreamLumaKey: video is not implemented");
  }

  void STDMETHODCALLTYPE
  VideoProcessorGetStreamStereoFormat(ID3D11VideoProcessor *processor, UINT stream_idx, WINBOOL *enabled, D3D11_VIDEO_PROCESSOR_STEREO_FORMAT *format, WINBOOL *left_view_frame0, WINBOOL *base_view_frame0, D3D11_VIDEO_PROCESSOR_STEREO_FLIP_MODE *flip_mode, int *mono_offset) final {
    WARN("D3D11VideoContext::VideoProcessorGetStreamStereoFormat: video is not implemented");
  }

  void STDMETHODCALLTYPE
  VideoProcessorGetStreamAutoProcessingMode(ID3D11VideoProcessor *processor, UINT stream_idx, WINBOOL *enabled) final {
    WARN("D3D11VideoContext::VideoProcessorGetStreamAutoProcessingMode: video is not implemented");
  }

  void STDMETHODCALLTYPE
  VideoProcessorGetStreamFilter(ID3D11VideoProcessor *processor, UINT stream_idx, D3D11_VIDEO_PROCESSOR_FILTER filter, WINBOOL *enabled, int *level) final {
    WARN("D3D11VideoContext::VideoProcessorGetStreamFilter: video is not implemented");
  }

  HRESULT STDMETHODCALLTYPE
  VideoProcessorGetStreamExtension(ID3D11VideoProcessor *processor, UINT stream_idx, const GUID *guid, UINT data_size, void *data) final {
    WARN("D3D11VideoContext::VideoProcessorGetStreamExtension: video is not implemented");
    return E_NOTIMPL;
  }

  HRESULT STDMETHODCALLTYPE
  VideoProcessorBlt(ID3D11VideoProcessor *processor, ID3D11VideoProcessorOutputView *view, UINT frame_idx, UINT stream_count, const D3D11_VIDEO_PROCESSOR_STREAM *streams) final {
    (void)frame_idx;
    auto *vp = static_cast<D3D11VideoProcessor *>(processor);
    auto *out_view = static_cast<D3D11VideoProcessorOutputView *>(view);
    if (!vp || !out_view)
      return E_INVALIDARG;
    return vp->Blt(context_, out_view, stream_count, streams);
  }

  HRESULT STDMETHODCALLTYPE
  NegotiateCryptoSessionKeyExchange(ID3D11CryptoSession *session, UINT data_size, void *data) final {
    WARN("D3D11VideoContext::NegotiateCryptoSessionKeyExchange: video is not implemented");
    return E_NOTIMPL;
  }

  void STDMETHODCALLTYPE
  EncryptionBlt(ID3D11CryptoSession *session, ID3D11Texture2D *src_surface, ID3D11Texture2D *dst_surface, UINT iv_size, void *iv) final {
    WARN("D3D11VideoContext::EncryptionBlt: video is not implemented");
  }

  void STDMETHODCALLTYPE
  DecryptionBlt(ID3D11CryptoSession *session, ID3D11Texture2D *src_surface, ID3D11Texture2D *dst_surface, D3D11_ENCRYPTED_BLOCK_INFO *block_info, UINT key_size, const void *key, UINT iv_size, void *iv) final {
    WARN("D3D11VideoContext::DecryptionBlt: video is not implemented");
  }

  void STDMETHODCALLTYPE
  StartSessionKeyRefresh(ID3D11CryptoSession *session, UINT random_number_size, void *random_number) final {
    WARN("D3D11VideoContext::StartSessionKeyRefresh: video is not implemented");
  }

  void STDMETHODCALLTYPE
  FinishSessionKeyRefresh(ID3D11CryptoSession *session) final {
    WARN("D3D11VideoContext::FinishSessionKeyRefresh: video is not implemented");
  }

  HRESULT STDMETHODCALLTYPE
  GetEncryptionBltKey(ID3D11CryptoSession *session, UINT key_size, void *key) final {
    WARN("D3D11VideoContext::GetEncryptionBltKey: video is not implemented");
    return E_NOTIMPL;
  }

  HRESULT STDMETHODCALLTYPE
  NegotiateAuthenticatedChannelKeyExchange(ID3D11AuthenticatedChannel *channel, UINT data_size, void *data) final {
    WARN("D3D11VideoContext::NegotiateAuthenticatedChannelKeyExchange: video is not implemented");
    return E_NOTIMPL;
  }

  HRESULT STDMETHODCALLTYPE
  QueryAuthenticatedChannel(ID3D11AuthenticatedChannel *channel, UINT input_size, const void *input, UINT output_size, void *output) final {
    WARN("D3D11VideoContext::QueryAuthenticatedChannel: video is not implemented");
    return E_NOTIMPL;
  }

  HRESULT STDMETHODCALLTYPE
  ConfigureAuthenticatedChannel(ID3D11AuthenticatedChannel *channel, UINT input_size, const void *input, D3D11_AUTHENTICATED_CONFIGURE_OUTPUT *output) final {
    WARN("D3D11VideoContext::ConfigureAuthenticatedChannel: video is not implemented");
    return E_NOTIMPL;
  }

  void STDMETHODCALLTYPE
  VideoProcessorSetStreamRotation(ID3D11VideoProcessor *processor, UINT stream_idx, WINBOOL enable, D3D11_VIDEO_PROCESSOR_ROTATION rotation) final {
    (void)processor;
    (void)stream_idx;
    (void)enable;
    (void)rotation;
  }

  void STDMETHODCALLTYPE
  VideoProcessorGetStreamRotation(ID3D11VideoProcessor *processor, UINT stream_idx, WINBOOL *enable, D3D11_VIDEO_PROCESSOR_ROTATION *rotation) final {
    (void)processor;
    (void)stream_idx;
    if (enable)
      *enable = FALSE;
    if (rotation)
      *rotation = D3D11_VIDEO_PROCESSOR_ROTATION_IDENTITY;
  }

  /* ID3D11VideoContext1 */
  HRESULT STDMETHODCALLTYPE SubmitDecoderBuffers1(
      ID3D11VideoDecoder *decoder, UINT buffer_count, const D3D11_VIDEO_DECODER_BUFFER_DESC1 *buffer_desc
  ) final {
    auto *dec = static_cast<D3D11VideoDecoder *>(decoder);
    if (!dec)
      return E_INVALIDARG;
    return dec->SubmitBuffers1(buffer_count, buffer_desc);
  }

  HRESULT STDMETHODCALLTYPE GetDataForNewHardwareKey(
      ID3D11CryptoSession *session, UINT input_size, const void *input_data, UINT64 *output_data
  ) final {
    (void)session;
    (void)input_size;
    (void)input_data;
    (void)output_data;
    return E_NOTIMPL;
  }

  HRESULT STDMETHODCALLTYPE
  CheckCryptoSessionStatus(ID3D11CryptoSession *session, D3D11_CRYPTO_SESSION_STATUS *status) final {
    (void)session;
    if (status)
      *status = D3D11_CRYPTO_SESSION_STATUS_OK;
    return E_NOTIMPL;
  }

  HRESULT STDMETHODCALLTYPE DecoderEnableDownsampling(
      ID3D11VideoDecoder *decoder, DXGI_COLOR_SPACE_TYPE colour_space, const D3D11_VIDEO_SAMPLE_DESC *output_desc,
      UINT reference_frame_count
  ) final {
    (void)decoder;
    (void)colour_space;
    (void)output_desc;
    (void)reference_frame_count;
    return E_NOTIMPL;
  }

  HRESULT STDMETHODCALLTYPE
  DecoderUpdateDownsampling(ID3D11VideoDecoder *decoder, const D3D11_VIDEO_SAMPLE_DESC *output_desc) final {
    (void)decoder;
    (void)output_desc;
    return E_NOTIMPL;
  }

  void STDMETHODCALLTYPE
  VideoProcessorSetOutputColorSpace1(ID3D11VideoProcessor *processor, DXGI_COLOR_SPACE_TYPE colour_space) final {
    if (auto *vp = static_cast<D3D11VideoProcessor *>(processor))
      vp->SetOutputColorSpace1(colour_space);
  }

  void STDMETHODCALLTYPE VideoProcessorSetOutputShaderUsage(ID3D11VideoProcessor *processor, WINBOOL shader_usage) final {
    (void)processor;
    (void)shader_usage;
  }

  void STDMETHODCALLTYPE
  VideoProcessorGetOutputColorSpace1(ID3D11VideoProcessor *processor, DXGI_COLOR_SPACE_TYPE *colour_space) final {
    if (auto *vp = static_cast<D3D11VideoProcessor *>(processor); vp && colour_space)
      *colour_space = vp->OutputColorSpace1();
  }

  void STDMETHODCALLTYPE
  VideoProcessorGetOutputShaderUsage(ID3D11VideoProcessor *processor, WINBOOL *shader_usage) final {
    (void)processor;
    if (shader_usage)
      *shader_usage = TRUE;
  }

  void STDMETHODCALLTYPE VideoProcessorSetStreamColorSpace1(
      ID3D11VideoProcessor *processor, UINT stream_index, DXGI_COLOR_SPACE_TYPE colour_space
  ) final {
    (void)stream_index;
    if (auto *vp = static_cast<D3D11VideoProcessor *>(processor))
      vp->SetStreamColorSpace1(colour_space);
  }

  void STDMETHODCALLTYPE VideoProcessorSetStreamMirror(
      ID3D11VideoProcessor *processor, UINT stream_index, WINBOOL enable, WINBOOL flip_horizontal, WINBOOL flip_vertical
  ) final {
    (void)processor;
    (void)stream_index;
    (void)enable;
    (void)flip_horizontal;
    (void)flip_vertical;
  }

  void STDMETHODCALLTYPE VideoProcessorGetStreamColorSpace1(
      ID3D11VideoProcessor *processor, UINT stream_index, DXGI_COLOR_SPACE_TYPE *colour_space
  ) final {
    (void)stream_index;
    if (auto *vp = static_cast<D3D11VideoProcessor *>(processor); vp && colour_space)
      *colour_space = vp->StreamColorSpace1();
  }

  void STDMETHODCALLTYPE VideoProcessorGetStreamMirror(
      ID3D11VideoProcessor *processor, UINT stream_index, WINBOOL *enable, WINBOOL *flip_horizontal,
      WINBOOL *flip_vertical
  ) final {
    (void)processor;
    (void)stream_index;
    if (enable)
      *enable = FALSE;
    if (flip_horizontal)
      *flip_horizontal = FALSE;
    if (flip_vertical)
      *flip_vertical = FALSE;
  }

  HRESULT STDMETHODCALLTYPE VideoProcessorGetBehaviorHints(
      ID3D11VideoProcessor *processor, UINT output_width, UINT output_height, DXGI_FORMAT output_format,
      UINT stream_count, const D3D11_VIDEO_PROCESSOR_STREAM_BEHAVIOR_HINT *streams, UINT *behaviour_hints
  ) final {
    (void)processor;
    (void)output_width;
    (void)output_height;
    (void)output_format;
    (void)stream_count;
    (void)streams;
    if (!behaviour_hints)
      return E_POINTER;
    *behaviour_hints = 0;
    return S_OK;
  }

private:
  ID3D11DeviceContext *context_;
};

} // namespace mullion
