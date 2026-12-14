#include "Metal.hpp"
#include "d3d11_private.h"
#include "d3d11_pipeline.hpp"
#include "d3d11_device.hpp"
#include "d3d11_shader.hpp"
#include "log/log.hpp"
#include "airconv_public.h"
#include "mullion_qos.hpp"
#include <atomic>
#include "thread.hpp"
#include <shared_mutex>
#include <unordered_map>

namespace mullion {

WMT::Reference<WMT::Function>
GetFragmentDepthBiasFunction(WMT::Device device) {
  static mullion::shared_mutex mutex;
  static std::unordered_map<uint64_t, WMT::Reference<WMT::Function>> cache;
  auto key = device.handle;
  {
    std::shared_lock lock(mutex);
    if (auto it = cache.find(key); it != cache.end())
      return it->second;
  }
  std::string source =
      "#include <metal_stdlib>\nusing namespace metal;\n"
      "struct In { float4 position [[position]]; };\n"
      "struct Out { float z [[depth(any)]]; };\n"
      "fragment Out fragment_depth_bias(In in [[stage_in]], uint viewport [[viewport_array_index]], "
      "constant float *ranges [[buffer(" + std::to_string(SM50_BINDING_INDEX_DEPTH_RANGES) + ")]]) {\n"
      "  Out out;\n"
      "  constant float *bias = ranges + " + std::to_string(2 * SM50_VIEWPORTS + 4) + ";\n"
      "  float z = in.position.z;\n"
      "  float slope = max(abs(dfdx(z)), abs(dfdy(z)));\n"
      "  float offset = bias[1] != 0 ? bias[1] * slope : 0;\n"
      "  if (bias[3] != 0) offset += bias[0] / bias[3];\n"
      "  if (bias[2] > 0) offset = min(offset, bias[2]);\n"
      "  if (bias[2] < 0) offset = max(offset, bias[2]);\n"
      "  uint range = viewport < " + std::to_string(SM50_VIEWPORTS) + "u ? 2 * viewport : 0;\n"
      "  float biased = clamp(z + offset, ranges[range], ranges[range + 1]);\n"
      "  out.z = bias[3] != 0 ? precise::divide(round(biased * bias[3]), bias[3]) : biased;\n"
      "  return out;\n"
      "}\n";
  WMT::Reference<WMT::Error> err;
  auto lib = device.newLibraryWithSource(source, err);
  if (!lib) {
    ERR("Failed to compile D3D11 fragment_depth_bias shader: ", err.description().getUTF8String());
    return {};
  }
  auto fn = lib.newFunction("fragment_depth_bias");
  std::unique_lock lock(mutex);
  return cache.try_emplace(key, std::move(fn)).first->second;
}

class MTLCompiledGraphicsPipelineImpl
    : public MTLCompiledGraphicsPipeline {
public:
  MTLCompiledGraphicsPipelineImpl(MTLD3D11Device *pDevice,
                              MTL_GRAPHICS_PIPELINE_DESC *pDesc)
      : targets(pDesc, false), topology_class(pDesc->TopologyClass), device_(pDevice),
        RasterizationEnabled(pDesc->RasterizationEnabled),
        FragmentDepthBias(pDesc->FragmentDepthBias) {

    VertexShader = pDesc->VertexShader->get_shader(ShaderVariantVertex{
        pDesc->InputLayout, pDesc->GSPassthrough, !pDesc->RasterizationEnabled, pDesc->ClipDistances != 0});

  }

  void GetPipeline(MTL_COMPILED_GRAPHICS_PIPELINE *pPipeline, bool statistics) final {
    if (statistics && description->PixelShader && !description->PipelineStatistics) {
      auto desc = *description;
      desc.PipelineStatistics = true;
      MTLCompiledGraphicsPipeline *pipeline;
      device_->CreateGraphicsPipeline(&desc, &pipeline);
      return pipeline->GetPipeline(pPipeline);
    }
    WaitDone();
    *pPipeline = {state_};
  }

  ThreadpoolWork *RunThreadpoolWork() {


    WMT::Reference<WMT::Error> err;
    MTL_COMPILED_SHADER vs, ps;
    if (!VertexShader->GetShader(&vs)) {
      return VertexShader;
    }
    if (targets.PixelShader && !targets.PixelShader->GetShader(&ps)) {
      return targets.PixelShader;
    }

    WMTRenderPipelineInfo info;
    WMT::InitializeRenderPipelineInfo(info);

    info.vertex_function = vs.Function;

    if (targets.PixelShader) {
      info.fragment_function = ps.Function;
    } else if (FragmentDepthBias) {
      info.fragment_function = GetFragmentDepthBiasFunction(device_->GetMTLDevice());
    }
    info.rasterization_enabled = RasterizationEnabled;

    targets.Fill(info);

    info.input_primitive_topology = topology_class;
    info.immutable_vertex_buffers = (1 << 16) | (1 << 29) | (1 << 30);
    info.immutable_fragment_buffers = (1 << 29) | (1 << 30);

    state_ = device_->GetMTLDevice().newRenderPipelineState(info, err);

    if (state_ == nullptr) {
      ERR("Failed to create PSO: ", err.description().getUTF8String());
      return this;
    }

    TraceGraphicsPipeline(state_.handle, *description);


    return this;
  }

private:
  PipelineTargets targets;
  WMTPrimitiveTopologyClass topology_class;
  MTLD3D11Device *device_;
  CompiledShader *VertexShader;
  WMT::Reference<WMT::RenderPipelineState> state_;
  bool RasterizationEnabled;
  bool FragmentDepthBias;
};

std::unique_ptr<MTLCompiledGraphicsPipeline>
CreateGraphicsPipeline(MTLD3D11Device *pDevice,
                       MTL_GRAPHICS_PIPELINE_DESC *pDesc) {
  return std::make_unique<MTLCompiledGraphicsPipelineImpl>(pDevice, pDesc);
}

class MTLCompiledComputePipelineImpl
    : public MTLCompiledComputePipeline {
public:
  MTLCompiledComputePipelineImpl(MTLD3D11Device *pDevice, ManagedShader shader)
      : device_(pDevice), shader_hash_(shader->sha1()) {
    ComputeShader = shader->get_shader(ShaderVariantDefault{});
    uint32_t total_tgsize = shader->reflection().ThreadgroupSize[0] *
                            shader->reflection().ThreadgroupSize[1] *
                            shader->reflection().ThreadgroupSize[2];
    // FIXME: might be different on AMD GPU, if it's ever supported
    tgsize_is_multiple_of_sgwidth = (total_tgsize % 32) == 0;
  }

  void GetPipeline(MTL_COMPILED_COMPUTE_PIPELINE *pPipeline) final {
    WaitDone();
    *pPipeline = {state_};
  }

  ThreadpoolWork *RunThreadpoolWork() {


    WMT::Reference<WMT::Error> err;
    MTL_COMPILED_SHADER cs;
    if (!ComputeShader->GetShader(&cs)) {
      return ComputeShader;
    }

    WMTComputePipelineInfo info;
    WMT::InitializeComputePipelineInfo(info);

    info.compute_function = cs.Function;
    info.tgsize_is_multiple_of_sgwidth = tgsize_is_multiple_of_sgwidth;
    info.immutable_buffers = (1 << 29) | (1 << 30);

    state_ = device_->GetMTLDevice().newComputePipelineState(info, err);

    if (!state_) {
      ERR("Failed to create compute PSO: ", err.description().getUTF8String());
      return this;
    }

    TRACE_IN(Shader, "D3D11 Compute:", state_.handle, " CS=", shader_hash_.string());


    return this;
  }

private:
  MTLD3D11Device *device_;
  CompiledShader *ComputeShader;
  Sha1Digest shader_hash_;
  WMT::Reference<WMT::ComputePipelineState> state_;
  bool tgsize_is_multiple_of_sgwidth;
};

std::unique_ptr<MTLCompiledComputePipeline>
CreateComputePipeline(MTLD3D11Device *pDevice, ManagedShader ComputeShader) {
  return std::make_unique<MTLCompiledComputePipelineImpl>(pDevice, ComputeShader);
}

} // namespace mullion