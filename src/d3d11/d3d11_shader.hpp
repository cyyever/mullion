#pragma once

#include "airconv_public.h"
#include "com/com_guid.hpp"
#include "d3d11_device.hpp"
#include "d3d11_device_child.hpp"
#include "d3d11_input_layout.hpp"
#include "d3d11_state_object.hpp"
#include "sha1/sha1_util.hpp"
#include "log/log.hpp"
#include "mullion_qos.hpp"
#include "mullion_shader_cache.hpp"
#include "util_cpu_fence.hpp"
#include <variant>

struct MTL_COMPILED_SHADER {
  /**
  NOTE: it's not retained by design
  */
  WMT::Function Function;
};

namespace mullion {
class Shader;
};
typedef mullion::Shader *ManagedShader;

DEFINE_COM_INTERFACE("e95ba1c7-e43f-49c3-a907-4ac669c9fb42", IMTLD3D11Shader)
    : public IUnknown {
  virtual ManagedShader GetManagedShader() = 0;
  // the context's hold on what is bound: without the application's count, which holds the device
  virtual void AddRefPrivate() = 0;
  virtual void ReleasePrivate() = 0;
};

namespace mullion {

class NullD3D10Shader {
public:
  NullD3D10Shader(IUnknown *discard) {}
};

template <typename Interface, typename D3D10Interface = NullD3D10Shader>
class TShaderBase : public MTLD3D11DeviceChild<Interface, IMTLD3D11Shader> {
private:
  ManagedShader shader;
  D3D10Interface d3d10;

public:
  TShaderBase(MTLD3D11Device *device, ManagedShader shader)
      : MTLD3D11DeviceChild<Interface, IMTLD3D11Shader>(device),
        shader(shader),
        d3d10(static_cast<Interface *>(this)) {}

  ~TShaderBase() {}

  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppvObject) {
    if (ppvObject == nullptr)
      return E_POINTER;

    *ppvObject = nullptr;

    if (riid == __uuidof(IUnknown) || riid == __uuidof(ID3D11DeviceChild) || riid == __uuidof(Interface)) {
      *ppvObject = ref_and_cast<Interface>(this);
      return S_OK;
    }

    if constexpr (!std::is_same<D3D10Interface, NullD3D10Shader>::value) {
      if (riid == __uuidof(ID3D10DeviceChild)
          || riid == __uuidof(typename D3D10Interface::ImplementedInterface)) {
        *ppvObject = ref_and_cast<D3D10Interface>(&d3d10);
        return S_OK;
      }
    }

    if (riid == __uuidof(IMTLD3D11Shader)) {
      *ppvObject = ref_and_cast<IMTLD3D11Shader>(this);
      return S_OK;
    }

    // FIXME: should it really be here?
    if (riid == __uuidof(IMTLD3D11StreamOutputLayout)) {
      return E_NOINTERFACE;
    }

    if (logQueryInterfaceError(__uuidof(Interface), riid)) {
      WARN("D3D11Shader: Unknown interface query ", str::format(riid));
    }

    return E_NOINTERFACE;
  }

  ManagedShader GetManagedShader() { return shader; }
};

struct ShaderVariantVertex {
  using this_type = ShaderVariantVertex;
  ManagedInputLayout input_layout_handle;
  uint32_t gs_passthrough;
  bool rasterization_disabled;
  bool clip_distance_varyings;
  bool operator==(const this_type &) const = default;
};

struct ShaderVariantPixel {
  using this_type = ShaderVariantPixel;
  uint32_t sample_mask;
  bool dual_source_blending;
  bool disable_depth_output;
  bool quantize_d24 = false;
  uint32_t unorm_output_reg_mask;
  bool pipeline_statistics = false;
  bool alpha_to_coverage = false;
  bool centered_samples = false;
  bool single_raster_sample = false;
  bool paired_samples = false;
  uint32_t clip_distances = 0;
  // a target-independent rasterizer's samples, and whether it rasterizes hulls (SM50_SHADER_PSO_PIXEL_SHADER_DATA)
  uint32_t forced_samples = 0;
  bool forced_hull = false;
  bool unorm24_depth = false;
  // its lines are SM50_SHADER_PSO_GEOMETRY_SHADER_DATA's diamond_lines, its triangles' depth bias its depth_bias
  bool diamond_lines = false;
  bool depth_bias = false;
  std::array<uint32_t, std::size(SM50_SHADER_PSO_PIXEL_SHADER_DATA{}.pixel_formats)> pixel_formats{};
  std::array<SM50_SHADER_BLEND, std::size(SM50_SHADER_PSO_PIXEL_SHADER_DATA{}.blend)> blend{};
  bool no_minmax_filter = false;
  bool operator==(const this_type &rhs) const = default;
};

// what stream output adds to a geometry pipeline's two stages: its layout (null for none) and whether this is the
// pass that only counts. and what a pipeline without a geometry shader needs: the input primitive
// (D3D10_SB_PRIMITIVE), and whether its mesh stage passes the primitives on to the rasterizer, lines as quadrilaterals
// or by the diamond rule, and triangles with the depth bias (SM50_SHADER_PSO_GEOMETRY_SHADER_DATA)
struct ShaderVariantStreamOutput {
  using this_type = ShaderVariantStreamOutput;
  IMTLD3D11StreamOutputLayout *layout;
  bool counting;
  uint32_t input_primitive;
  bool pass_through;
  bool quad_lines;
  bool diamond_lines;
  bool depth_bias;
  bool operator==(const this_type &rhs) const = default;
};

struct ShaderVariantTessellationVertexHull {
  using this_type = ShaderVariantTessellationVertexHull;
  ManagedInputLayout input_layout_handle;
  ManagedShader vertex_shader_handle;
  SM50_INDEX_BUFFER_FORMAT index_buffer_format;
  uint32_t max_potential_tess_factor;
  uint32_t mesh_vertex_size;
  // the geometry shader that runs after the domain shader, in its mesh stage (null for none), and the most
  // threadgroups a mesh grid may have (0 when the device tells none)
  ManagedShader geometry_shader_handle;
  uint32_t max_mesh_threadgroups;
  // stream output's layout and pass, which the geometry shader or its place has (dxbc::tessellation_geometry)
  ShaderVariantStreamOutput stream_output;
  bool operator==(const this_type &rhs) const = default;
};

struct ShaderVariantTessellationDomain {
  using this_type = ShaderVariantTessellationDomain;
  ManagedShader hull_shader_handle;
  uint32_t max_potential_tess_factor;
  uint32_t mesh_vertex_size;
  bool rasterization_disabled;
  ManagedShader geometry_shader_handle;
  uint32_t max_mesh_threadgroups;
  bool clip_distance_varyings;
  ShaderVariantStreamOutput stream_output;
  bool operator==(const this_type &rhs) const = default;
};

struct ShaderVariantGeometryVertex {
  using this_type = ShaderVariantGeometryVertex;
  ManagedInputLayout input_layout_handle;
  ManagedShader geometry_shader_handle; // null for stream output alone
  SM50_INDEX_BUFFER_FORMAT index_buffer_format;
  bool strip_topology;
  ShaderVariantStreamOutput stream_output;
  bool operator==(const this_type &rhs) const = default;
};

// what a target-independent rasterizer's mesh stage takes of the pixel shader (SM50_SHADER_PSO_GEOMETRY_SHADER_DATA's
// conservative members): it passes the vertex shader's primitives on conservatively, as hulls or not, and blends the
// shader's inputs as it interpolates them
struct ShaderVariantConservative {
  using this_type = ShaderVariantConservative;
  bool on = false;
  bool hull = false;
  bool barycentrics = false;
  uint32_t flat_inputs = 0;
  uint32_t noperspective_inputs = 0;
  bool operator==(const this_type &rhs) const = default;
};

// a variant of the geometry shader, or of the vertex shader itself for stream output alone
struct ShaderVariantGeometry {
  using this_type = ShaderVariantGeometry;
  ManagedShader vertex_shader_handle;
  bool strip_topology;
  ShaderVariantStreamOutput stream_output;
  bool pipeline_statistics;
  bool clip_distance_varyings;
  ShaderVariantConservative conservative{};
  bool operator==(const this_type &rhs) const = default;
};

struct ShaderVariantDefault {
  using this_type = ShaderVariantDefault;
  bool operator==(const this_type &) const = default;
};

using ShaderVariant =
    std::variant<ShaderVariantDefault, ShaderVariantVertex, ShaderVariantPixel,
                 ShaderVariantTessellationVertexHull,
                 ShaderVariantTessellationDomain,
                 ShaderVariantGeometryVertex, ShaderVariantGeometry>;

// work the thread pool runs, which is done once it has run
class ThreadpoolWork {
public:
  virtual ~ThreadpoolWork() = default;
  virtual ThreadpoolWork *RunThreadpoolWork() = 0;
  bool
  GetIsDone() {
    return ready_;
  }
  void
  SetIsDone(bool state) {
    ready_.store(state);
    ready_.notify_all();
  }
  // blocks until it has run, counted as a pipeline wait (pipeline_waits)
  void
  WaitDone() {
    pipeline_waits::Time([&] { return ready_.load(std::memory_order_acquire); },
                         [&] { wait_while(ready_, false, std::memory_order_acquire); });
  }

protected:
  std::atomic_bool ready_ = false;
};

class CompiledShader : public ThreadpoolWork {
public:
  /**
  return false if it's not ready
   */
  virtual bool GetShader(MTL_COMPILED_SHADER *pShaderData) = 0;
};

class Shader {
public:
  virtual ~Shader() = default;
  /* FIXME: exposed implementation detail */
  virtual sm50_shader_t handle() = 0;
  /* FIXME: exposed implementation detail */
  virtual MTL_SHADER_REFLECTION &reflection() = 0;
  virtual MTL_SM50_SHADER_ARGUMENT *constant_buffers_info() = 0;
  virtual MTL_SM50_SHADER_ARGUMENT *arguments_info() = 0;
  virtual CompiledShader *get_shader(ShaderVariant variant) = 0;
  CompiledShader *
  get_pixel_shader(ShaderVariantPixel variant, std::span<const WMTPixelFormat> formats, IMTLD3D11BlendState *blend,
                   bool minmax_filtering) {
    // UNORM correction is emitted only for declared pixel-shader outputs.
    variant.unorm_output_reg_mask &= reflection().PixelShader.ValidRenderTargets;
    variant.no_minmax_filter = !minmax_filtering;
    variant.pixel_formats = PixelShaderOutputFormats(reflection().PixelShader, formats, variant.dual_source_blending);
    WMTRenderPipelineBlendInfo targets{};
    for (unsigned i = 0; i < formats.size(); i++)
      targets.colors[i].pixel_format = formats[i];
    variant.blend = blend->SetupMetalPipelineDescriptor(&targets, formats.size(), reflection().PixelShader.ValidRenderTargets);
    // the pixel shader makes the coverage where Metal does not (IMTLD3D11BlendState::SetupMetalPipelineDescriptor)
    variant.alpha_to_coverage &= !reflection().PixelShader.HasCoverageOutput && !formats.empty() &&
                                 (IsIntegerFormat(WMTPixelFormat(ORIGINAL_FORMAT(formats[0]))) || variant.blend[0].blend);
    return get_shader(variant);
  }
  virtual const Sha1Digest& sha1() = 0;
  virtual void dump() = 0;

  virtual WMT::Reference<WMT::DispatchData> find_cached_variant(Sha1Digest &key) = 0;
  virtual void update_cached_variant(Sha1Digest &key, WMT::DispatchData data) = 0;
};

template <typename Variant>
std::unique_ptr<CompiledShader>
CreateVariantShader(MTLD3D11Device *, ManagedShader, Variant);

} // namespace mullion

namespace std {
template <> struct hash<mullion::ShaderVariant> {
  size_t operator()(const mullion::ShaderVariant &v) const noexcept {
    size_t seed = v.index() + 0x9e3779b97f4a7c15ULL;
    auto combine = [&](size_t h) noexcept {
      seed ^= h + 0x9e3779b97f4a7c15ULL + (seed << 6) + (seed >> 2);
    };
    auto hashVal = [&](const auto &x) noexcept {
      using T = std::decay_t<decltype(x)>;
      if constexpr (std::is_enum_v<T>)
        combine(static_cast<size_t>(x));
      else if constexpr (std::is_pointer_v<T>)
        combine(std::hash<const void *>{}(x));
      else
        combine(std::hash<T>{}(x));
    };
    auto hashSO = [&](const mullion::ShaderVariantStreamOutput &so) noexcept {
      hashVal(so.layout);
      hashVal(so.counting);
      hashVal(so.input_primitive);
      hashVal(so.pass_through);
      hashVal(so.quad_lines);
      hashVal(so.diamond_lines);
      hashVal(so.depth_bias);
    };
    std::visit(
        [&](const auto &x) noexcept {
          using T = std::decay_t<decltype(x)>;
          if constexpr (std::is_same_v<T, mullion::ShaderVariantDefault>) {
          } else if constexpr (std::is_same_v<T, mullion::ShaderVariantVertex>) {
            hashVal(x.input_layout_handle);
            hashVal(x.gs_passthrough);
            hashVal(x.rasterization_disabled);
            hashVal(x.clip_distance_varyings);
          } else if constexpr (std::is_same_v<T, mullion::ShaderVariantPixel>) {
            hashVal(x.sample_mask);
            hashVal(x.dual_source_blending);
            hashVal(x.disable_depth_output);
            hashVal(x.quantize_d24);
            hashVal(x.unorm_output_reg_mask);
            hashVal(x.pipeline_statistics);
            hashVal(x.alpha_to_coverage);
            hashVal(x.centered_samples);
            hashVal(x.single_raster_sample);
            hashVal(x.paired_samples);
            hashVal(x.clip_distances);
            hashVal(x.forced_samples);
            hashVal(x.forced_hull);
            hashVal(x.unorm24_depth);
            hashVal(x.diamond_lines);
            hashVal(x.depth_bias);
            for (auto fmt : x.pixel_formats)
              hashVal(fmt);
            for (const auto &b : x.blend) {
              hashVal(b.blend);
              hashVal(b.logic);
              hashVal(b.src);
              hashVal(b.dst);
              hashVal(b.op);
              hashVal(b.src_alpha);
              hashVal(b.dst_alpha);
              hashVal(b.op_alpha);
              hashVal(b.logic_op);
              for (auto bit : b.bits)
                hashVal(bit);
            }
            hashVal(x.no_minmax_filter);
          } else if constexpr (std::is_same_v<T, mullion::ShaderVariantTessellationVertexHull>) {
            hashVal(x.input_layout_handle);
            hashVal(x.vertex_shader_handle);
            hashVal(x.index_buffer_format);
            hashVal(x.max_potential_tess_factor);
            hashVal(x.mesh_vertex_size);
            hashVal(x.geometry_shader_handle);
            hashVal(x.max_mesh_threadgroups);
            hashSO(x.stream_output);
          } else if constexpr (std::is_same_v<T, mullion::ShaderVariantTessellationDomain>) {
            hashVal(x.hull_shader_handle);
            hashVal(x.max_potential_tess_factor);
            hashVal(x.mesh_vertex_size);
            hashVal(x.rasterization_disabled);
            hashVal(x.geometry_shader_handle);
            hashVal(x.max_mesh_threadgroups);
            hashVal(x.clip_distance_varyings);
            hashSO(x.stream_output);
          } else if constexpr (std::is_same_v<T, mullion::ShaderVariantGeometryVertex>) {
            hashVal(x.input_layout_handle);
            hashVal(x.geometry_shader_handle);
            hashVal(x.index_buffer_format);
            hashVal(x.strip_topology);
            hashSO(x.stream_output);
          } else if constexpr (std::is_same_v<T, mullion::ShaderVariantGeometry>) {
            hashVal(x.vertex_shader_handle);
            hashVal(x.strip_topology);
            hashSO(x.stream_output);
            hashVal(x.pipeline_statistics);
            hashVal(x.clip_distance_varyings);
            hashVal(x.conservative.on);
            hashVal(x.conservative.hull);
            hashVal(x.conservative.barycentrics);
            hashVal(x.conservative.flat_inputs);
            hashVal(x.conservative.noperspective_inputs);
          }
        },
        v
    );
    return seed;
  }
};
} // namespace std
