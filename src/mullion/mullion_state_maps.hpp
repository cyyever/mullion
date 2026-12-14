#pragma once

#include "Metal.hpp"
#include "mullion_geometry.hpp"
#include <cstdint>

namespace mullion {

inline constexpr WMTCompareFunction kCompareFunctionMap[] = {
    WMTCompareFunctionNever, // padding 0
    WMTCompareFunctionNever, // 1 - 1
    WMTCompareFunctionLess,
    WMTCompareFunctionEqual,
    WMTCompareFunctionLessEqual,
    WMTCompareFunctionGreater,
    WMTCompareFunctionNotEqual,
    WMTCompareFunctionGreaterEqual,
    WMTCompareFunctionAlways, // 8 - 1
};

inline constexpr WMTSamplerAddressMode kAddressModeMap[] = {
    WMTSamplerAddressModeRepeat,            // 1 - 1 (WRAP)
    WMTSamplerAddressModeMirrorRepeat,      // MIRROR
    WMTSamplerAddressModeClampToEdge,       // CLAMP
    WMTSamplerAddressModeClampToBorderColor, // BORDER
    WMTSamplerAddressModeMirrorClampToEdge, // 5 - 1 (MIRROR_ONCE)
};

inline constexpr WMTStencilOperation kStencilOperationMap[] = {
    WMTStencilOperationZero, // invalid
    WMTStencilOperationKeep,
    WMTStencilOperationZero,
    WMTStencilOperationReplace,
    WMTStencilOperationIncrementClamp,
    WMTStencilOperationDecrementClamp,
    WMTStencilOperationInvert,
    WMTStencilOperationIncrementWrap,
    WMTStencilOperationDecrementWrap,
};

inline constexpr WMTBlendOperation kBlendOpMap[] = {
    WMTBlendOperationAdd, // padding 0
    WMTBlendOperationAdd,
    WMTBlendOperationSubtract,
    WMTBlendOperationReverseSubtract,
    WMTBlendOperationMin,
    WMTBlendOperationMax,
};

// in the alpha slot a color factor reads its alpha (BlendColor is the constant's alpha there)
inline constexpr WMTBlendFactor kBlendFactorMap[] = {
    WMTBlendFactorZero, // padding 0
    WMTBlendFactorZero,
    WMTBlendFactorOne,
    WMTBlendFactorSourceColor,
    WMTBlendFactorOneMinusSourceColor,
    WMTBlendFactorSourceAlpha,
    WMTBlendFactorOneMinusSourceAlpha,
    WMTBlendFactorDestinationAlpha,
    WMTBlendFactorOneMinusDestinationAlpha,
    WMTBlendFactorDestinationColor,
    WMTBlendFactorOneMinusDestinationColor,
    WMTBlendFactorSourceAlphaSaturated,
    WMTBlendFactorZero,       // invalid, 12
    WMTBlendFactorZero,       // invalid, 13
    WMTBlendFactorBlendColor, // BLEND_FACTOR
    WMTBlendFactorOneMinusBlendColor,
    WMTBlendFactorSource1Color,
    WMTBlendFactorOneMinusSource1Color,
    WMTBlendFactorSource1Alpha,
    WMTBlendFactorOneMinusSource1Alpha,
    WMTBlendFactorBlendAlpha,
    WMTBlendFactorOneMinusBlendAlpha,
};

// D3D's mask has red to alpha in bits 0 to 3, Metal's in bits 3 to 0
constexpr WMTColorWriteMask
to_metal_write_mask(uint8_t mask) {
  return WMTColorWriteMask((mask & 1) << 3 | (mask & 2) << 1 | (mask & 4) >> 1 | (mask & 8) >> 3);
}

// adjacency and patch lists draw points: a geometry or tessellation stage expands them
inline bool
to_metal_primitive_type(D3D_PRIMITIVE_TOPOLOGY topo, WMTPrimitiveType &primitive, uint32_t &control_point_num) {
  control_point_num = is_patch_list(topo) ? topo - D3D_PRIMITIVE_TOPOLOGY_1_CONTROL_POINT_PATCHLIST + 1 : 0;
  switch (topo) {
  case D3D_PRIMITIVE_TOPOLOGY_POINTLIST:
  case D3D_PRIMITIVE_TOPOLOGY_LINELIST:
  case D3D_PRIMITIVE_TOPOLOGY_LINESTRIP:
  case D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST:
  case D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP:
    primitive = WMTPrimitiveType(topo - D3D_PRIMITIVE_TOPOLOGY_POINTLIST);
    return true;
  default:
    primitive = WMTPrimitiveTypePoint;
    return control_point_num || is_adjacency_topology(topo);
  }
}

} // namespace mullion
