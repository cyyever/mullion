#ifndef __WINEMETAL_THUNKS_H
#define __WINEMETAL_THUNKS_H

#include "winemetal.h"

#define WMT_FIELD_MB_VAL(type, name)      _Alignas(8) type name;
#define WMT_FIELD_MB_DEF(type, name, def) _Alignas(8) type name;
#define WMT_FIELD_MB_OBJ(cls, name)       _Alignas(8) obj_handle_t name;
#define WMT_FIELD_MB_REF(type, name)      _Alignas(8) uint64_t name;
#define WMT_FIELD_MB_CREF(type, name)     _Alignas(8) uint64_t name;
#define WMT_FIELD_MB_OUT(type, name)     _Alignas(8) uint64_t name;
#define WMT_FIELD_MB_ERR(name)            _Alignas(8) uint64_t name;
#define WMT_FIELD_MB_PTR(type, name)      _Alignas(8) uint64_t name;
#define WMT_FIELD_EMPTY

#define WMT_DFIELD_MB_VAL(type, name)      _Alignas(8) type name;
#define WMT_DFIELD_MB_DEF(type, name, def) _Alignas(8) type name;
#define WMT_DFIELD_MB_OBJ(cls, name)       _Alignas(8) obj_handle_t name;
#define WMT_DFIELD_MB_REF(type, name)      _Alignas(8) uint64_t name;
#define WMT_DFIELD_MB_CREF(type, name)     _Alignas(8) uint64_t name;
#define WMT_DFIELD_MB_OUT(type, name)     _Alignas(8) uint64_t name;
#define WMT_DFIELD_MB_ERR(name)            _Alignas(8) uint64_t name;
#define WMT_DFIELD_MB_PTR(type, name)      _Alignas(8) uint64_t name;
#define WMT_DFIELD_EMPTY                _Alignas(8) uint64_t _unused;

#define MB_R(name, ret, params)                                                                                        \
  struct wmt_call_##name {                                                                                             \
    WMT_MAP(WMT_FIELD_, WMT_EMPTY, params)                                                                             \
    _Alignas(8) ret _ret;                                                                                              \
  };
#define MB_D(name, params)                                                                                             \
  struct wmt_call_##name {                                                                                             \
    WMT_MAP(WMT_DFIELD_, WMT_EMPTY, params)                                                                            \
  };
#define MB_X(name)
#define MB_T(name)
WMT_EXPAND_CALLS
#undef MB_R
#undef MB_D
#undef MB_X
#undef MB_T

// handwritten parameter blocks for the X entries
struct unixcall_copy_all_devices {
  _Alignas(8) obj_handle_t ret;
};

struct unixcall_mtlbinaryarchive_serialize {
  _Alignas(8) obj_handle_t archive;
  _Alignas(8) uint64_t url;
  _Alignas(8) obj_handle_t ret_error;
};

struct unixcall_wmtflight_write {
  _Alignas(8) uint64_t reason;
  _Alignas(8) uint64_t directory;
  _Alignas(8) uint64_t executable;
  _Alignas(8) uint64_t records;
  _Alignas(8) uint64_t count;
  _Alignas(8) uint64_t frequency;
  _Alignas(8) uint64_t now;
  _Alignas(8) uint64_t lost;
  _Alignas(8) uint64_t overwritten;
};

struct unixcall_wmtvideodecoder_new {
  obj_handle_t device;
  uint32_t width;
  uint32_t height;
  uint32_t codec;
  uint32_t flags;
  obj_handle_t ret;
};
struct unixcall_wmtvideodecoder_destroy {
  obj_handle_t decoder;
};
struct unixcall_wmtvideodecoder_decode {
  obj_handle_t decoder;
  obj_handle_t dst_y_texture;
  obj_handle_t dst_uv_texture;
  struct WMTConstMemoryPointer pic_params;
  struct WMTConstMemoryPointer qmatrix;
  struct WMTConstMemoryPointer slices;
  struct WMTConstMemoryPointer bitstream;
  struct WMTMemoryPointer out_nv12;
  uint32_t pic_params_size;
  uint32_t qmatrix_size;
  uint32_t slice_count;
  uint32_t slice_stride;
  uint32_t bitstream_size;
  uint32_t dst_slice;
  uint32_t out_width;
  uint32_t out_height;
  uint32_t out_stride;
  int32_t ret;
};
struct unixcall_wmtvideoprocessor_blt {
  obj_handle_t device;
  obj_handle_t src_y_texture;
  obj_handle_t src_uv_texture;
  obj_handle_t dst_y_texture;
  obj_handle_t dst_uv_texture;
  uint32_t src_slice;
  uint32_t dst_slice;
  uint32_t src_x;
  uint32_t src_y;
  uint32_t src_w;
  uint32_t src_h;
  uint32_t dst_x;
  uint32_t dst_y;
  uint32_t dst_w;
  uint32_t dst_h;
  uint32_t flags;
  int32_t ret;
};

_Static_assert(sizeof(struct unixcall_wmtvideodecoder_new) == 32, "VideoToolbox bridge ABI");
_Static_assert(sizeof(struct unixcall_wmtvideodecoder_destroy) == 8, "VideoToolbox bridge ABI");
_Static_assert(sizeof(struct unixcall_wmtvideodecoder_decode) == 104, "VideoToolbox bridge ABI");
_Static_assert(sizeof(struct unixcall_wmtvideoprocessor_blt) == 88, "VideoToolbox bridge ABI");

#endif
