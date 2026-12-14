#pragma once

#include <cstdlib>
#include <string_view>

/*
 * This header file contains shader-related enumerations that are designed to be
 * implementation-independent in case we need these for other projects
 */

namespace mullion {

inline bool
AirconvSkipped(std::string_view name) {
  const char *skip = std::getenv("MULLION_AIRCONV_SKIP");
  return skip && std::string_view(skip).contains(name);
}

} // namespace mullion

namespace mullion::shader::common {

enum class ScalerDataType {
  Float,
  Uint,
  Int,
  /* Unsupported in Metal */
  Double,
};

enum class ResourceType {
  TextureBuffer,
  Texture1D,
  Texture1DArray,
  Texture2D,
  Texture2DArray,
  Texture2DMultisampled,
  Texture2DMultisampledArray,
  Texture3D,
  TextureCube,
  TextureCubeArray,
  NonApplicable,
};

/* It's often called System Generated Value in DirectX */
enum class InputAttribute {
  VertexId,
  InstanceId,

  /* For compute */

  /* uint? */
  ThreadId,
  /* uint3 */
  ThreadIdInGroup,
  /* uint? */
  ThreadGroupId,
  /* uint */
  ThreadIdInGroupFlatten,

  /* Fragment */
  PrimitiveId,
  CoverageMask,
  // whether the pixel's square is inside the primitive, which only a conservative rasterizer knows (SV_InnerCoverage)
  InnerCoverage,

  /* Hull */
  OutputControlPointId,
  ForkInstanceId,
  JoinInstanceId,

  /* Domain */
  Domain,

  /* Geometry */
  GSInstanceId,
};

} // namespace mullion::shader::common