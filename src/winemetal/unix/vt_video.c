#import <CoreFoundation/CoreFoundation.h>
#import <CoreMedia/CoreMedia.h>
#import <CoreVideo/CoreVideo.h>
#import <IOSurface/IOSurface.h>
#import <Metal/Metal.h>
#import <VideoToolbox/VideoToolbox.h>
#include <dispatch/dispatch.h>
#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "bridge_internal.h"

extern obj_handle_t wmt_vt_video_decoder_create(obj_handle_t device, uint32_t width, uint32_t height, uint32_t codec);
extern void wmt_vt_video_decoder_destroy(obj_handle_t handle);
extern int32_t wmt_vt_video_decoder_decode(struct unixcall_wmtvideodecoder_decode *p);
extern int32_t wmt_vt_video_processor_blt(struct unixcall_wmtvideoprocessor_blt *p);

NTSTATUS _WMTVideoDecoder_new(void *obj) {
  struct unixcall_wmtvideodecoder_new *p = (struct unixcall_wmtvideodecoder_new *)obj;
  p->ret = wmt_vt_video_decoder_create(p->device, p->width, p->height, p->codec);
  return STATUS_SUCCESS;
}

NTSTATUS _WMTVideoDecoder_destroy(void *obj) {
  struct unixcall_wmtvideodecoder_destroy *p = (struct unixcall_wmtvideodecoder_destroy *)obj;
  wmt_vt_video_decoder_destroy(p->decoder);
  return STATUS_SUCCESS;
}

NTSTATUS _WMTVideoDecoder_decode(void *obj) {
  struct unixcall_wmtvideodecoder_decode *p = (struct unixcall_wmtvideodecoder_decode *)obj;
  p->ret = wmt_vt_video_decoder_decode(p);
  return STATUS_SUCCESS;
}

NTSTATUS _WMTVideoProcessor_blt(void *obj) {
  struct unixcall_wmtvideoprocessor_blt *p = (struct unixcall_wmtvideoprocessor_blt *)obj;
  p->ret = wmt_vt_video_processor_blt(p);
  return STATUS_SUCCESS;
}

/* Packed DXVA2 H.264 & HEVC structures matching Windows <dxva.h> */
#pragma pack(push, 1)
struct wmt_dxva_pic_params_h264 {
  uint16_t wFrameWidthInMbsMinus1;
  uint16_t wFrameHeightInMbsMinus1;
  uint8_t CurrPic;
  uint8_t num_ref_frames;
  uint16_t wBitFields;
  uint8_t bit_depth_luma_minus8;
  uint8_t bit_depth_chroma_minus8;
  uint16_t Reserved16Bits;
  uint32_t StatusReportFeedbackNumber;
  uint8_t RefFrameList[16];
  int32_t CurrFieldOrderCnt[2];
  int32_t FieldOrderCntList[16][2];
  int8_t pic_init_qs_minus26;
  int8_t chroma_qp_index_offset;
  int8_t second_chroma_qp_index_offset;
  uint8_t ContinuationFlag;
  int8_t pic_init_qp_minus26;
  uint8_t num_ref_idx_l0_active_minus1;
  uint8_t num_ref_idx_l1_active_minus1;
  uint8_t Reserved8BitsA;
  uint16_t FrameNumList[16];
  uint32_t UsedForReferenceFlags;
  uint16_t NonExistingFrameFlags;
  uint16_t frame_num;
  uint8_t log2_max_frame_num_minus4;
  uint8_t pic_order_cnt_type;
  uint8_t log2_max_pic_order_cnt_lsb_minus4;
  uint8_t delta_pic_order_always_zero_flag;
  uint8_t direct_8x8_inference_flag;
  uint8_t entropy_coding_mode_flag;
  uint8_t pic_order_present_flag;
  uint8_t num_slice_groups_minus1;
  uint8_t slice_group_map_type;
  uint8_t deblocking_filter_control_present_flag;
  uint8_t redundant_pic_cnt_present_flag;
  uint8_t Reserved8BitsB;
  uint16_t slice_group_change_rate_minus1;
};

struct wmt_dxva_qmatrix_h264 {
  uint8_t bScalingLists4x4[6][16];
  uint8_t bScalingLists8x8[2][64];
};

struct wmt_dxva_pic_params_hevc {
  uint16_t PicWidthInMinCbsY;
  uint16_t PicHeightInMinCbsY;
  uint16_t wFormatAndSequenceInfoFlags;
  uint8_t CurrPic;
  uint8_t sps_max_dec_pic_buffering_minus1;
  uint8_t log2_min_luma_coding_block_size_minus3;
  uint8_t log2_diff_max_min_luma_coding_block_size;
  uint8_t log2_min_transform_block_size_minus2;
  uint8_t log2_diff_max_min_transform_block_size;
  uint8_t max_transform_hierarchy_depth_inter;
  uint8_t max_transform_hierarchy_depth_intra;
  uint8_t num_short_term_ref_pic_sets;
  uint8_t num_long_term_ref_pics_sps;
  uint8_t num_ref_idx_l0_default_active_minus1;
  uint8_t num_ref_idx_l1_default_active_minus1;
  int8_t init_qp_minus26;
  uint8_t ucNumDeltaPocsOfRefRpsIdx;
  uint16_t wNumBitsForShortTermRPSInSlice;
  uint16_t ReservedBits2;
  uint32_t dwCodingParamToolFlags;
  uint32_t dwCodingSettingPicturePropertyFlags;
  int8_t pps_cb_qp_offset;
  int8_t pps_cr_qp_offset;
  uint8_t num_tile_columns_minus1;
  uint8_t num_tile_rows_minus1;
  uint16_t column_width_minus1[19];
  uint16_t row_height_minus1[21];
  uint8_t diff_cu_qp_delta_depth;
  int8_t pps_beta_offset_div2;
  int8_t pps_tc_offset_div2;
  uint8_t log2_parallel_merge_level_minus2;
  int32_t CurrPicOrderCntVal;
  uint8_t RefPicList[15];
  uint8_t ReservedBits5;
  int32_t PicOrderCntValList[15];
  uint8_t RefPicSetStCurrBefore[8];
  uint8_t RefPicSetStCurrAfter[8];
  uint8_t RefPicSetLtCurr[8];
  uint16_t ReservedBits6;
  uint16_t ReservedBits7;
  uint32_t StatusReportFeedbackNumber;
};

struct wmt_dxva_slice_short {
  uint32_t BSNALunitDataLocation;
  uint32_t SliceBytesInBuffer;
  uint16_t wBadSliceChopping;
};
#pragma pack(pop)

_Static_assert(sizeof(struct wmt_dxva_pic_params_h264) == 230, "DXVA_PicParams_H264 header size");
_Static_assert(sizeof(struct wmt_dxva_qmatrix_h264) == 224, "DXVA_Qmatrix_H264 size");
_Static_assert(sizeof(struct wmt_dxva_pic_params_hevc) == 232, "DXVA_PicParams_HEVC size");
_Static_assert(sizeof(struct wmt_dxva_slice_short) == 10, "DXVA_Slice_Short size");

/* --- RBSP / Exp-Golomb bit writer (shared by H.264 & HEVC) --- */

struct nal_bw {
  uint8_t *buf;
  size_t cap;
  size_t bit_pos;
  int overflow;
};

static void bw_init(struct nal_bw *bw, uint8_t *buf, size_t cap) {
  bw->buf = buf;
  bw->cap = cap;
  bw->bit_pos = 0;
  bw->overflow = 0;
  memset(buf, 0, cap);
}

static void bw_put_bit(struct nal_bw *bw, uint32_t bit) {
  size_t byte_idx = bw->bit_pos >> 3;
  if (byte_idx >= bw->cap) {
    bw->overflow = 1;
    return;
  }
  if (bit & 1u)
    bw->buf[byte_idx] |= (uint8_t)(1u << (7u - (bw->bit_pos & 7u)));
  bw->bit_pos++;
}

static void bw_put_bits(struct nal_bw *bw, uint32_t val, int n) {
  for (int i = n - 1; i >= 0; i--)
    bw_put_bit(bw, (val >> i) & 1u);
}

static void bw_put_ue(struct nal_bw *bw, uint32_t val) {
  uint32_t code = val + 1u;
  int bits = 0;
  for (uint32_t t = code; t > 1u; t >>= 1)
    bits++;
  for (int i = 0; i < bits; i++)
    bw_put_bit(bw, 0);
  bw_put_bits(bw, code, bits + 1);
}

static void bw_put_se(struct nal_bw *bw, int32_t val) {
  uint32_t u = val > 0 ? (uint32_t)(2 * val - 1) : (uint32_t)(-2 * val);
  bw_put_ue(bw, u);
}

static void bw_put_rbsp_trailing(struct nal_bw *bw) {
  bw_put_bit(bw, 1);
  while (bw->bit_pos & 7u)
    bw_put_bit(bw, 0);
}

static size_t rbsp_to_ebsp(
    const uint8_t *rbsp, size_t rbsp_len, size_t hdr_len, uint8_t *ebsp, size_t ebsp_cap
) {
  if (rbsp_len < hdr_len || ebsp_cap < hdr_len)
    return 0;
  size_t out = 0;
  for (size_t i = 0; i < hdr_len; i++)
    ebsp[out++] = rbsp[i];
  int zero_count = 0;
  for (size_t i = hdr_len; i < rbsp_len; i++) {
    uint8_t b = rbsp[i];
    if (zero_count == 2 && b <= 3) {
      if (out >= ebsp_cap)
        return 0;
      ebsp[out++] = 0x03;
      zero_count = 0;
    }
    if (out >= ebsp_cap)
      return 0;
    ebsp[out++] = b;
    zero_count = (b == 0) ? (zero_count + 1) : 0;
  }
  return out;
}

/* --- H.264 SPS / PPS synthesis --- */

static const uint8_t kZigzag4x4[16] = {
    0, 1, 4, 8, 5, 2, 3, 6, 9, 12, 13, 10, 7, 11, 14, 15,
};

static const uint8_t kZigzag8x8[64] = {
    0,  1,  8,  16, 9,  2,  3,  10, 17, 24, 32, 25, 18, 11, 4,  5,  12, 19, 26, 33, 40, 48,
    41, 34, 27, 20, 13, 6,  7,  14, 21, 28, 35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23,
    30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63,
};

static void bw_put_scaling_list(struct nal_bw *bw, const uint8_t *list, int size, const uint8_t *scan) {
  int last_scale = 8;
  for (int i = 0; i < size; i++) {
    int target = list[scan[i]];
    if (target == 0)
      target = 16;
    int delta = target - last_scale;
    if (delta > 127)
      delta -= 256;
    else if (delta < -128)
      delta += 256;
    bw_put_se(bw, delta);
    last_scale = target;
  }
}

static size_t build_h264_sps(
    const struct wmt_dxva_pic_params_h264 *pp, uint32_t out_width, uint32_t out_height, uint8_t profile_idc,
    uint8_t *out_ebsp, size_t out_cap
) {
  uint8_t rbsp[256];
  struct nal_bw bw;
  bw_init(&bw, rbsp, sizeof(rbsp));

  uint16_t bf = pp->wBitFields;
  uint32_t frame_mbs_only = (bf >> 12) & 1u;
  uint32_t mbaff = (bf >> 1) & 1u;
  uint32_t coded_w = (uint32_t)(pp->wFrameWidthInMbsMinus1 + 1u) * 16u;
  uint32_t coded_h = (uint32_t)(pp->wFrameHeightInMbsMinus1 + 1u) * 16u;
  uint8_t level_idc = (coded_w > 1920 || coded_h > 1088) ? 51 : 42;

  bw_put_bits(&bw, 0x67, 8);
  bw_put_bits(&bw, profile_idc, 8);
  bw_put_bits(&bw, 0x00, 8);
  bw_put_bits(&bw, level_idc, 8);
  bw_put_ue(&bw, 0);

  if (profile_idc == 100) {
    uint32_t chroma_idc = (bf >> 4) & 3u;
    if (chroma_idc == 0)
      chroma_idc = 1;
    bw_put_ue(&bw, chroma_idc);
    bw_put_ue(&bw, pp->bit_depth_luma_minus8);
    bw_put_ue(&bw, pp->bit_depth_chroma_minus8);
    bw_put_bit(&bw, 0);
    bw_put_bit(&bw, 0);
  }

  bw_put_ue(&bw, pp->log2_max_frame_num_minus4);
  bw_put_ue(&bw, pp->pic_order_cnt_type);
  if (pp->pic_order_cnt_type == 0) {
    bw_put_ue(&bw, pp->log2_max_pic_order_cnt_lsb_minus4);
  } else if (pp->pic_order_cnt_type == 1) {
    bw_put_bit(&bw, pp->delta_pic_order_always_zero_flag & 1u);
    bw_put_se(&bw, 0);
    bw_put_se(&bw, 0);
    bw_put_ue(&bw, 0);
  }

  uint32_t max_refs = pp->num_ref_frames > 16 ? 16 : pp->num_ref_frames;
  bw_put_ue(&bw, max_refs);
  bw_put_bit(&bw, 1);
  bw_put_ue(&bw, pp->wFrameWidthInMbsMinus1);

  uint32_t height_in_map_units_minus1 =
      frame_mbs_only ? pp->wFrameHeightInMbsMinus1
                     : (pp->wFrameHeightInMbsMinus1 >= 1u ? ((pp->wFrameHeightInMbsMinus1 + 1u) / 2u - 1u) : 0u);
  bw_put_ue(&bw, height_in_map_units_minus1);
  bw_put_bit(&bw, frame_mbs_only);
  if (!frame_mbs_only)
    bw_put_bit(&bw, mbaff);
  bw_put_bit(&bw, pp->direct_8x8_inference_flag & 1u);

  uint32_t crop_right = (out_width > 0 && out_width < coded_w) ? ((coded_w - out_width) / 2u) : 0u;
  uint32_t crop_unit_y = frame_mbs_only ? 2u : 4u;
  uint32_t crop_bottom = (out_height > 0 && out_height < coded_h) ? ((coded_h - out_height) / crop_unit_y) : 0u;
  if (crop_right || crop_bottom) {
    bw_put_bit(&bw, 1);
    bw_put_ue(&bw, 0);
    bw_put_ue(&bw, crop_right);
    bw_put_ue(&bw, 0);
    bw_put_ue(&bw, crop_bottom);
  } else {
    bw_put_bit(&bw, 0);
  }
  /* VUI with max_num_reorder_frames = 0 so VideoToolbox emits frames immediately in DXVA decode order */
  bw_put_bit(&bw, 1); /* vui_parameters_present_flag */
  bw_put_bit(&bw, 0); /* aspect_ratio_info_present_flag */
  bw_put_bit(&bw, 0); /* overscan_info_present_flag */
  bw_put_bit(&bw, 0); /* video_signal_type_present_flag */
  bw_put_bit(&bw, 0); /* chroma_loc_info_present_flag */
  bw_put_bit(&bw, 0); /* timing_info_present_flag */
  bw_put_bit(&bw, 0); /* nal_hrd_parameters_present_flag */
  bw_put_bit(&bw, 0); /* vcl_hrd_parameters_present_flag */
  bw_put_bit(&bw, 0); /* pic_struct_present_flag */
  bw_put_bit(&bw, 1); /* bitstream_restriction_flag */
  bw_put_bit(&bw, 1); /* motion_vectors_over_pic_boundaries_flag */
  bw_put_ue(&bw, 0);  /* max_bytes_per_pic_denom */
  bw_put_ue(&bw, 0);  /* max_bits_per_mb_denom */
  bw_put_ue(&bw, 11); /* log2_max_mv_length_horizontal */
  bw_put_ue(&bw, 11); /* log2_max_mv_length_vertical */
  bw_put_ue(&bw, 0);  /* max_num_reorder_frames */
  bw_put_ue(&bw, max_refs > 0 ? max_refs : 4); /* max_dec_frame_buffering */
  bw_put_rbsp_trailing(&bw);

  if (bw.overflow)
    return 0;
  return rbsp_to_ebsp(rbsp, bw.bit_pos >> 3, 1, out_ebsp, out_cap);
}

static size_t build_h264_pps(
    const struct wmt_dxva_pic_params_h264 *pp, const struct wmt_dxva_qmatrix_h264 *qm, uint8_t profile_idc,
    uint8_t *out_ebsp, size_t out_cap
) {
  uint8_t rbsp[512];
  struct nal_bw bw;
  bw_init(&bw, rbsp, sizeof(rbsp));

  uint16_t bf = pp->wBitFields;
  uint32_t constrained_intra = (bf >> 7) & 1u;
  uint32_t weighted_pred = (bf >> 8) & 1u;
  uint32_t weighted_bipred = (bf >> 9) & 3u;
  uint32_t transform_8x8 = (bf >> 13) & 1u;

  bw_put_bits(&bw, 0x68, 8);
  bw_put_ue(&bw, 0);
  bw_put_ue(&bw, 0);
  bw_put_bit(&bw, pp->entropy_coding_mode_flag & 1u);
  bw_put_bit(&bw, pp->pic_order_present_flag & 1u);
  bw_put_ue(&bw, 0);
  bw_put_ue(&bw, pp->num_ref_idx_l0_active_minus1);
  bw_put_ue(&bw, pp->num_ref_idx_l1_active_minus1);
  bw_put_bit(&bw, weighted_pred);
  bw_put_bits(&bw, weighted_bipred, 2);
  bw_put_se(&bw, pp->pic_init_qp_minus26);
  bw_put_se(&bw, pp->pic_init_qs_minus26);
  bw_put_se(&bw, pp->chroma_qp_index_offset);
  bw_put_bit(&bw, pp->deblocking_filter_control_present_flag & 1u);
  bw_put_bit(&bw, constrained_intra);
  bw_put_bit(&bw, pp->redundant_pic_cnt_present_flag & 1u);

  if (profile_idc == 100) {
    bw_put_bit(&bw, transform_8x8);
    if (qm != NULL) {
      bw_put_bit(&bw, 1);
      for (int i = 0; i < 6; i++) {
        bw_put_bit(&bw, 1);
        bw_put_scaling_list(&bw, qm->bScalingLists4x4[i], 16, kZigzag4x4);
      }
      if (transform_8x8) {
        for (int i = 0; i < 2; i++) {
          bw_put_bit(&bw, 1);
          bw_put_scaling_list(&bw, qm->bScalingLists8x8[i], 64, kZigzag8x8);
        }
      }
    } else {
      bw_put_bit(&bw, 0);
    }
    bw_put_se(&bw, pp->second_chroma_qp_index_offset);
  }

  bw_put_rbsp_trailing(&bw);
  if (bw.overflow)
    return 0;
  return rbsp_to_ebsp(rbsp, bw.bit_pos >> 3, 1, out_ebsp, out_cap);
}

/* --- HEVC VPS / SPS / PPS synthesis --- */

static void bw_put_hevc_ptl(struct nal_bw *bw, uint8_t profile_idc, uint8_t level_idc) {
  bw_put_bits(bw, 0, 2);           /* general_profile_space */
  bw_put_bit(bw, 0);               /* general_tier_flag */
  bw_put_bits(bw, profile_idc, 5); /* general_profile_idc (1 = Main) */
  bw_put_bits(bw, 1u << (31u - profile_idc), 32); /* general_profile_compatibility_flag */
  bw_put_bit(bw, 1);               /* general_progressive_source_flag */
  bw_put_bit(bw, 0);               /* general_interlaced_source_flag */
  bw_put_bit(bw, 0);               /* general_non_packed_constraint_flag */
  bw_put_bit(bw, 1);               /* general_frame_only_constraint_flag */
  bw_put_bits(bw, 0, 32);          /* general_reserved_zero_44bits (hi) */
  bw_put_bits(bw, 0, 12);          /* general_reserved_zero_44bits (lo) */
  bw_put_bits(bw, level_idc, 8);   /* general_level_idc (120 = 4.0, 153 = 5.1) */
}

static size_t build_hevc_vps(const struct wmt_dxva_pic_params_hevc *pp, uint8_t *out_ebsp, size_t out_cap) {
  uint8_t rbsp[128];
  struct nal_bw bw;
  bw_init(&bw, rbsp, sizeof(rbsp));

  bw_put_bits(&bw, (32u << 1), 8); /* NAL type 32 (VPS) */
  bw_put_bits(&bw, 0x01, 8);       /* nuh_temporal_id_plus1 = 1 */
  bw_put_bits(&bw, 0, 4);          /* vps_video_parameter_set_id */
  bw_put_bits(&bw, 3, 2);          /* vps_base_layer_internal/available */
  bw_put_bits(&bw, 0, 6);          /* vps_max_layers_minus1 */
  bw_put_bits(&bw, 0, 3);          /* vps_max_sub_layers_minus1 */
  bw_put_bit(&bw, 1);              /* vps_temporal_id_nesting_flag */
  bw_put_bits(&bw, 0xFFFF, 16);    /* vps_reserved_0xffff_16bits */
  bw_put_hevc_ptl(&bw, 1, 153);
  bw_put_bit(&bw, 0); /* vps_sub_layer_ordering_info_present_flag */
  uint32_t max_buf = pp->sps_max_dec_pic_buffering_minus1;
  bw_put_ue(&bw, max_buf); /* vps_max_dec_pic_buffering_minus1[0] */
  bw_put_ue(&bw, max_buf); /* vps_max_num_reorder_pics[0] */
  bw_put_ue(&bw, 0);       /* vps_max_latency_increase_plus1[0] */
  bw_put_bits(&bw, 0, 6);  /* vps_max_layer_id */
  bw_put_ue(&bw, 0);       /* vps_num_layer_sets_minus1 */
  bw_put_bit(&bw, 0);      /* vps_timing_info_present_flag */
  bw_put_bit(&bw, 0);      /* vps_extension_flag */
  bw_put_rbsp_trailing(&bw);

  if (bw.overflow)
    return 0;
  return rbsp_to_ebsp(rbsp, bw.bit_pos >> 3, 2, out_ebsp, out_cap);
}

static size_t build_hevc_sps(
    const struct wmt_dxva_pic_params_hevc *pp, uint32_t out_width, uint32_t out_height, uint8_t *out_ebsp,
    size_t out_cap
) {
  uint8_t rbsp[256];
  struct nal_bw bw;
  bw_init(&bw, rbsp, sizeof(rbsp));

  uint16_t fseq = pp->wFormatAndSequenceInfoFlags;
  uint32_t chroma_idc = fseq & 3u;
  if (chroma_idc == 0)
    chroma_idc = 1;
  uint32_t separate_colour = (fseq >> 2) & 1u;
  uint32_t bit_depth_luma_m8 = (fseq >> 3) & 7u;
  uint32_t bit_depth_chroma_m8 = (fseq >> 6) & 7u;
  uint32_t log2_max_poc_lsb_m4 = (fseq >> 9) & 0xFu;

  uint32_t min_cb_m3 = pp->log2_min_luma_coding_block_size_minus3 > 3u ? 3u : pp->log2_min_luma_coding_block_size_minus3;
  uint32_t min_cb_size = 1u << (min_cb_m3 + 3u);
  uint32_t coded_w = (uint32_t)pp->PicWidthInMinCbsY * min_cb_size;
  uint32_t coded_h = (uint32_t)pp->PicHeightInMinCbsY * min_cb_size;

  uint32_t tools = pp->dwCodingParamToolFlags;
  uint32_t amp_enabled = (tools >> 1) & 1u;
  uint32_t sao_enabled = (tools >> 2) & 1u;
  uint32_t pcm_enabled = (tools >> 3) & 1u;
  uint32_t lt_ref_present = (tools >> 17) & 1u;
  uint32_t temporal_mvp = (tools >> 18) & 1u;
  uint32_t strong_intra = (tools >> 19) & 1u;

  bw_put_bits(&bw, (33u << 1), 8); /* NAL type 33 (SPS) */
  bw_put_bits(&bw, 0x01, 8);
  bw_put_bits(&bw, 0, 4); /* sps_video_parameter_set_id */
  bw_put_bits(&bw, 0, 3); /* sps_max_sub_layers_minus1 */
  bw_put_bit(&bw, 1);     /* sps_temporal_id_nesting_flag */
  bw_put_hevc_ptl(&bw, 1, 153);
  bw_put_ue(&bw, 0); /* sps_seq_parameter_set_id */
  bw_put_ue(&bw, chroma_idc);
  if (chroma_idc == 3)
    bw_put_bit(&bw, separate_colour);
  bw_put_ue(&bw, coded_w);
  bw_put_ue(&bw, coded_h);

  uint32_t crop_right = (out_width > 0 && out_width < coded_w) ? ((coded_w - out_width) / 2u) : 0u;
  uint32_t crop_bottom = (out_height > 0 && out_height < coded_h) ? ((coded_h - out_height) / 2u) : 0u;
  if (crop_right || crop_bottom) {
    bw_put_bit(&bw, 1);
    bw_put_ue(&bw, 0);
    bw_put_ue(&bw, crop_right);
    bw_put_ue(&bw, 0);
    bw_put_ue(&bw, crop_bottom);
  } else {
    bw_put_bit(&bw, 0);
  }

  bw_put_ue(&bw, bit_depth_luma_m8);
  bw_put_ue(&bw, bit_depth_chroma_m8);
  bw_put_ue(&bw, log2_max_poc_lsb_m4);
  bw_put_bit(&bw, 0); /* sps_sub_layer_ordering_info_present_flag */
  uint32_t max_buf = pp->sps_max_dec_pic_buffering_minus1;
  bw_put_ue(&bw, max_buf);
  bw_put_ue(&bw, max_buf);
  bw_put_ue(&bw, 0);
  bw_put_ue(&bw, min_cb_m3);
  bw_put_ue(&bw, pp->log2_diff_max_min_luma_coding_block_size);
  bw_put_ue(&bw, pp->log2_min_transform_block_size_minus2);
  bw_put_ue(&bw, pp->log2_diff_max_min_transform_block_size);
  bw_put_ue(&bw, pp->max_transform_hierarchy_depth_inter);
  bw_put_ue(&bw, pp->max_transform_hierarchy_depth_intra);
  bw_put_bit(&bw, 0); /* scaling_list_enabled_flag */
  bw_put_bit(&bw, amp_enabled);
  bw_put_bit(&bw, sao_enabled);
  bw_put_bit(&bw, pcm_enabled);
  if (pcm_enabled) {
    bw_put_bits(&bw, (tools >> 4) & 0xFu, 4);
    bw_put_bits(&bw, (tools >> 8) & 0xFu, 4);
    bw_put_ue(&bw, (tools >> 12) & 3u);
    bw_put_ue(&bw, (tools >> 14) & 3u);
    bw_put_bit(&bw, (tools >> 16) & 1u);
  }
  bw_put_ue(&bw, 0); /* num_short_term_ref_pic_sets = 0 (slice headers carry inline RPS) */
  bw_put_bit(&bw, lt_ref_present);
  if (lt_ref_present)
    bw_put_ue(&bw, 0); /* num_long_term_ref_pics_sps */
  bw_put_bit(&bw, temporal_mvp);
  bw_put_bit(&bw, strong_intra);
  bw_put_bit(&bw, 0); /* vui_parameters_present_flag */
  bw_put_bit(&bw, 0); /* sps_extension_present_flag */
  bw_put_rbsp_trailing(&bw);

  if (bw.overflow)
    return 0;
  return rbsp_to_ebsp(rbsp, bw.bit_pos >> 3, 2, out_ebsp, out_cap);
}

static size_t build_hevc_pps(const struct wmt_dxva_pic_params_hevc *pp, uint8_t *out_ebsp, size_t out_cap) {
  uint8_t rbsp[256];
  struct nal_bw bw;
  bw_init(&bw, rbsp, sizeof(rbsp));

  uint32_t tools = pp->dwCodingParamToolFlags;
  uint32_t props = pp->dwCodingSettingPicturePropertyFlags;

  bw_put_bits(&bw, (34u << 1), 8); /* NAL type 34 (PPS) */
  bw_put_bits(&bw, 0x01, 8);
  bw_put_ue(&bw, 0); /* pps_pic_parameter_set_id */
  bw_put_ue(&bw, 0); /* pps_seq_parameter_set_id */
  bw_put_bit(&bw, (tools >> 20) & 1u); /* dependent_slice_segments_enabled_flag */
  bw_put_bit(&bw, (tools >> 21) & 1u); /* output_flag_present_flag */
  bw_put_bits(&bw, (tools >> 22) & 7u, 3); /* num_extra_slice_header_bits */
  bw_put_bit(&bw, (tools >> 25) & 1u); /* sign_data_hiding_enabled_flag */
  bw_put_bit(&bw, (tools >> 26) & 1u); /* cabac_init_present_flag */
  bw_put_ue(&bw, pp->num_ref_idx_l0_default_active_minus1);
  bw_put_ue(&bw, pp->num_ref_idx_l1_default_active_minus1);
  bw_put_se(&bw, pp->init_qp_minus26);
  bw_put_bit(&bw, (props >> 0) & 1u); /* constrained_intra_pred_flag */
  bw_put_bit(&bw, (props >> 1) & 1u); /* transform_skip_enabled_flag */
  uint32_t cu_qp_delta = (props >> 2) & 1u;
  bw_put_bit(&bw, cu_qp_delta);
  if (cu_qp_delta)
    bw_put_ue(&bw, pp->diff_cu_qp_delta_depth);
  bw_put_se(&bw, pp->pps_cb_qp_offset);
  bw_put_se(&bw, pp->pps_cr_qp_offset);
  bw_put_bit(&bw, (props >> 3) & 1u); /* pps_slice_chroma_qp_offsets_present_flag */
  bw_put_bit(&bw, (props >> 4) & 1u); /* weighted_pred_flag */
  bw_put_bit(&bw, (props >> 5) & 1u); /* weighted_bipred_flag */
  bw_put_bit(&bw, (props >> 6) & 1u); /* transquant_bypass_enabled_flag */
  uint32_t tiles_enabled = (props >> 7) & 1u;
  uint32_t entropy_sync = (props >> 8) & 1u;
  bw_put_bit(&bw, tiles_enabled);
  bw_put_bit(&bw, entropy_sync);
  if (tiles_enabled) {
    uint32_t cols_m1 = pp->num_tile_columns_minus1 < 19 ? pp->num_tile_columns_minus1 : 18;
    uint32_t rows_m1 = pp->num_tile_rows_minus1 < 21 ? pp->num_tile_rows_minus1 : 20;
    uint32_t uniform = (props >> 9) & 1u;
    bw_put_ue(&bw, cols_m1);
    bw_put_ue(&bw, rows_m1);
    bw_put_bit(&bw, uniform);
    if (!uniform) {
      for (uint32_t i = 0; i < cols_m1; i++)
        bw_put_ue(&bw, pp->column_width_minus1[i]);
      for (uint32_t i = 0; i < rows_m1; i++)
        bw_put_ue(&bw, pp->row_height_minus1[i]);
    }
    bw_put_bit(&bw, (props >> 10) & 1u); /* loop_filter_across_tiles_enabled_flag */
  }
  bw_put_bit(&bw, (props >> 11) & 1u); /* pps_loop_filter_across_slices_enabled_flag */
  uint32_t deblock_override = (props >> 12) & 1u;
  uint32_t deblock_disabled = (props >> 13) & 1u;
  uint32_t deblock_ctrl = deblock_override || deblock_disabled || pp->pps_beta_offset_div2 || pp->pps_tc_offset_div2;
  bw_put_bit(&bw, deblock_ctrl);
  if (deblock_ctrl) {
    bw_put_bit(&bw, deblock_override);
    bw_put_bit(&bw, deblock_disabled);
    if (!deblock_disabled) {
      bw_put_se(&bw, pp->pps_beta_offset_div2);
      bw_put_se(&bw, pp->pps_tc_offset_div2);
    }
  }
  bw_put_bit(&bw, 0);                  /* pps_scaling_list_data_present_flag */
  bw_put_bit(&bw, (props >> 14) & 1u); /* lists_modification_present_flag */
  bw_put_ue(&bw, pp->log2_parallel_merge_level_minus2);
  bw_put_bit(&bw, (props >> 15) & 1u); /* slice_segment_header_extension_present_flag */
  bw_put_bit(&bw, 0);                  /* pps_extension_present_flag */
  bw_put_rbsp_trailing(&bw);

  if (bw.overflow)
    return 0;
  return rbsp_to_ebsp(rbsp, bw.bit_pos >> 3, 2, out_ebsp, out_cap);
}

/* --- VideoToolbox + Zero-Copy Metal Blit decoder state --- */

struct wmt_vt_decoder {
  uint32_t width;
  uint32_t height;
  uint32_t codec; /* 0 = H.264, 1 = HEVC, 2 = VP9 */

  id<MTLDevice> mtl_device;
  id<MTLCommandQueue> mtl_queue;
  dispatch_semaphore_t inflight_sem;

  CMVideoFormatDescriptionRef format_desc;
  VTDecompressionSessionRef session;

  uint8_t last_vps[160];
  size_t last_vps_len;
  uint8_t last_sps[300];
  size_t last_sps_len;
  uint8_t last_pps[600];
  size_t last_pps_len;

  uint8_t *avcc_buf;
  size_t avcc_cap;

  uint32_t vp9_session_w;
  uint32_t vp9_session_h;

  CVPixelBufferRef last_pixel_buffer;
  OSStatus last_status;
};

static void vt_decode_callback(
    void *decompression_output_refcon, void *source_frame_refcon, OSStatus status, VTDecodeInfoFlags info_flags,
    CVImageBufferRef image_buffer, CMTime presentation_time_stamp, CMTime presentation_duration
) {
  (void)source_frame_refcon;
  (void)info_flags;
  (void)presentation_time_stamp;
  (void)presentation_duration;
  struct wmt_vt_decoder *dec = (struct wmt_vt_decoder *)decompression_output_refcon;
  if (!dec)
    return;
  dec->last_status = status;
  if (status == noErr && image_buffer) {
    if (dec->last_pixel_buffer)
      CVPixelBufferRelease(dec->last_pixel_buffer);
    dec->last_pixel_buffer = CVPixelBufferRetain(image_buffer);
  }
}

static void vt_decoder_reset_session(struct wmt_vt_decoder *dec) {
  if (dec->session) {
    VTDecompressionSessionInvalidate(dec->session);
    CFRelease(dec->session);
    dec->session = NULL;
  }
  if (dec->last_pixel_buffer) {
    CVPixelBufferRelease(dec->last_pixel_buffer);
    dec->last_pixel_buffer = NULL;
  }
  if (dec->format_desc) {
    CFRelease(dec->format_desc);
    dec->format_desc = NULL;
  }
  dec->last_vps_len = 0;
  dec->last_sps_len = 0;
  dec->last_pps_len = 0;
  dec->vp9_session_w = 0;
  dec->vp9_session_h = 0;
}

static OSStatus vt_decoder_ensure_vp9_session(struct wmt_vt_decoder *dec, uint32_t width, uint32_t height) {
  if (dec->session && dec->vp9_session_w == width && dec->vp9_session_h == height)
    return noErr;

  vt_decoder_reset_session(dec);

  static dispatch_once_t vp9_reg_once;
  dispatch_once(&vp9_reg_once, ^{
    VTRegisterSupplementalVideoDecoderIfAvailable(kCMVideoCodecType_VP9);
  });

  /* ISO/IEC 14496-12 vpcC fullbox (version=1, profile=0, level=41, 8-bit 4:2:0, BT.709) */
  uint8_t vpcc[12] = {0x01, 0x00, 0x00, 0x00, 0x00, 0x29, 0x82, 0x01, 0x01, 0x01, 0x00, 0x00};
  CFDataRef vpcc_data = CFDataCreate(kCFAllocatorDefault, vpcc, sizeof(vpcc));
  CFMutableDictionaryRef atoms =
      CFDictionaryCreateMutable(kCFAllocatorDefault, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
  CFDictionarySetValue(atoms, CFSTR("vpcC"), vpcc_data);
  CFRelease(vpcc_data);

  CFMutableDictionaryRef exts =
      CFDictionaryCreateMutable(kCFAllocatorDefault, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
  CFDictionarySetValue(exts, kCMFormatDescriptionExtension_SampleDescriptionExtensionAtoms, atoms);
  CFRelease(atoms);

  OSStatus st = CMVideoFormatDescriptionCreate(
      kCFAllocatorDefault, kCMVideoCodecType_VP9, (int32_t)width, (int32_t)height, exts, &dec->format_desc
  );
  CFRelease(exts);
  if (st != noErr)
    return st;

  CFMutableDictionaryRef dst_attrs =
      CFDictionaryCreateMutable(kCFAllocatorDefault, 2, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
  int32_t pix_fmt = kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange;
  CFNumberRef pix_fmt_num = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &pix_fmt);
  CFDictionarySetValue(dst_attrs, kCVPixelBufferPixelFormatTypeKey, pix_fmt_num);
  CFRelease(pix_fmt_num);
  CFDictionaryRef iosurface_props =
      CFDictionaryCreate(kCFAllocatorDefault, NULL, NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
  CFDictionarySetValue(dst_attrs, kCVPixelBufferIOSurfacePropertiesKey, iosurface_props);
  CFRelease(iosurface_props);

  VTDecompressionOutputCallbackRecord cb = {.decompressionOutputCallback = vt_decode_callback,
                                            .decompressionOutputRefCon = dec};
  st = VTDecompressionSessionCreate(kCFAllocatorDefault, dec->format_desc, NULL, dst_attrs, &cb, &dec->session);
  CFRelease(dst_attrs);
  if (st != noErr) {
    vt_decoder_reset_session(dec);
    return st;
  }

  VTSessionSetProperty(dec->session, kVTDecompressionPropertyKey_RealTime, kCFBooleanTrue);
  dec->vp9_session_w = width;
  dec->vp9_session_h = height;
  return noErr;
}

static OSStatus vt_decoder_ensure_session(
    struct wmt_vt_decoder *dec, const uint8_t *vps, size_t vps_len, const uint8_t *sps, size_t sps_len,
    const uint8_t *pps, size_t pps_len
) {
  if (dec->session && dec->last_vps_len == vps_len && dec->last_sps_len == sps_len && dec->last_pps_len == pps_len &&
      (vps_len == 0 || memcmp(dec->last_vps, vps, vps_len) == 0) && memcmp(dec->last_sps, sps, sps_len) == 0 &&
      memcmp(dec->last_pps, pps, pps_len) == 0) {
    return noErr;
  }

  vt_decoder_reset_session(dec);

  OSStatus st;
  if (dec->codec == 1) {
    const uint8_t *param_ptrs[3] = {vps, sps, pps};
    size_t param_sizes[3] = {vps_len, sps_len, pps_len};
    st = CMVideoFormatDescriptionCreateFromHEVCParameterSets(
        kCFAllocatorDefault, 3, param_ptrs, param_sizes, 4, NULL, &dec->format_desc
    );
  } else {
    const uint8_t *param_ptrs[2] = {sps, pps};
    size_t param_sizes[2] = {sps_len, pps_len};
    st = CMVideoFormatDescriptionCreateFromH264ParameterSets(
        kCFAllocatorDefault, 2, param_ptrs, param_sizes, 4, &dec->format_desc
    );
  }
  if (st != noErr)
    return st;

  CFMutableDictionaryRef decoder_spec = CFDictionaryCreateMutable(
      kCFAllocatorDefault, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks
  );
  CFDictionarySetValue(decoder_spec, kVTVideoDecoderSpecification_EnableHardwareAcceleratedVideoDecoder, kCFBooleanTrue);

  CFMutableDictionaryRef dst_attrs = CFDictionaryCreateMutable(
      kCFAllocatorDefault, 2, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks
  );
  int32_t pix_fmt = kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange;
  CFNumberRef pix_fmt_num = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &pix_fmt);
  CFDictionarySetValue(dst_attrs, kCVPixelBufferPixelFormatTypeKey, pix_fmt_num);
  CFRelease(pix_fmt_num);

  CFDictionaryRef iosurface_props = CFDictionaryCreate(
      kCFAllocatorDefault, NULL, NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks
  );
  CFDictionarySetValue(dst_attrs, kCVPixelBufferIOSurfacePropertiesKey, iosurface_props);
  CFRelease(iosurface_props);

  VTDecompressionOutputCallbackRecord cb = {.decompressionOutputCallback = vt_decode_callback,
                                            .decompressionOutputRefCon = dec};

  st = VTDecompressionSessionCreate(
      kCFAllocatorDefault, dec->format_desc, decoder_spec, dst_attrs, &cb, &dec->session
  );
  CFRelease(decoder_spec);
  CFRelease(dst_attrs);

  if (st != noErr) {
    vt_decoder_reset_session(dec);
    return st;
  }

  VTSessionSetProperty(dec->session, kVTDecompressionPropertyKey_RealTime, kCFBooleanTrue);

  if (vps_len <= sizeof(dec->last_vps) && sps_len <= sizeof(dec->last_sps) && pps_len <= sizeof(dec->last_pps)) {
    if (vps_len)
      memcpy(dec->last_vps, vps, vps_len);
    dec->last_vps_len = vps_len;
    memcpy(dec->last_sps, sps, sps_len);
    dec->last_sps_len = sps_len;
    memcpy(dec->last_pps, pps, pps_len);
    dec->last_pps_len = pps_len;
  }
  return noErr;
}

#define VT_MAX_INFLIGHT_BLITS 4

static int vt_sync_mode(void) {
  static int cached = -1;
  if (cached < 0) {
    const char *env = getenv("MULLION_VT_SYNC");
    cached = (env && env[0] == '1') ? 1 : 0;
  }
  return cached;
}

static void vt_resolve_device_and_queue(obj_handle_t handle, id<MTLDevice> *out_dev, id<MTLCommandQueue> *out_queue) {
  *out_dev = nil;
  *out_queue = nil;
  if (!handle)
    return;
  id obj = (id)(uintptr_t)handle;
  if ([obj conformsToProtocol:@protocol(MTLCommandQueue)]) {
    id<MTLCommandQueue> q = (id<MTLCommandQueue>)obj;
    *out_queue = [q retain];
    *out_dev = [[q device] retain];
  } else {
    id<MTLDevice> d = (id<MTLDevice>)obj;
    *out_dev = [d retain];
    *out_queue = [d newCommandQueue];
  }
}

static pthread_mutex_t g_vt_sync_mutex = PTHREAD_MUTEX_INITIALIZER;
static id<MTLCommandQueue> g_vt_sync_queue = nil;
static id<MTLEvent> g_vt_sync_event = nil;
static uint64_t g_vt_sync_seq_next = 0;
static uint64_t g_vt_sync_seq_committed = 0;

static uint64_t vt_sync_begin(id<MTLDevice> dev, id<MTLCommandQueue> queue, id<MTLCommandBuffer> cmdBuf) {
  pthread_mutex_lock(&g_vt_sync_mutex);
  if (!g_vt_sync_event || g_vt_sync_event.device != dev) {
    [g_vt_sync_event release];
    g_vt_sync_event = [dev newEvent];
    g_vt_sync_seq_next = 0;
    __atomic_store_n(&g_vt_sync_seq_committed, 0, __ATOMIC_RELEASE);
  }
  g_vt_sync_queue = queue;
  uint64_t committed = __atomic_load_n(&g_vt_sync_seq_committed, __ATOMIC_ACQUIRE);
  if (g_vt_sync_event && committed > 0)
    [cmdBuf encodeWaitForEvent:g_vt_sync_event value:committed];
  uint64_t next = ++g_vt_sync_seq_next;
  pthread_mutex_unlock(&g_vt_sync_mutex);
  return next;
}

static void vt_sync_encode_signal(id<MTLCommandBuffer> cmdBuf, uint64_t next) {
  pthread_mutex_lock(&g_vt_sync_mutex);
  if (g_vt_sync_event)
    [cmdBuf encodeSignalEvent:g_vt_sync_event value:next];
  pthread_mutex_unlock(&g_vt_sync_mutex);
}

static void vt_sync_mark_committed(uint64_t next) {
  pthread_mutex_lock(&g_vt_sync_mutex);
  uint64_t cur = __atomic_load_n(&g_vt_sync_seq_committed, __ATOMIC_RELAXED);
  if (next > cur)
    __atomic_store_n(&g_vt_sync_seq_committed, next, __ATOMIC_RELEASE);
  pthread_mutex_unlock(&g_vt_sync_mutex);
}

void wmt_vt_encode_pending_wait(id<MTLCommandQueue> queue, id<MTLCommandBuffer> cmdbuf) {
  uint64_t committed = __atomic_load_n(&g_vt_sync_seq_committed, __ATOMIC_ACQUIRE);
  if (!committed)
    return;
  pthread_mutex_lock(&g_vt_sync_mutex);
  committed = __atomic_load_n(&g_vt_sync_seq_committed, __ATOMIC_ACQUIRE);
  if (g_vt_sync_event && g_vt_sync_queue == queue && committed > 0)
    [cmdbuf encodeWaitForEvent:g_vt_sync_event value:committed];
  pthread_mutex_unlock(&g_vt_sync_mutex);
}

// VideoToolbox submits to a legacy queue even when the device renders through Metal 4.
void wmt_vt_wait_for_video(id<MTL4CommandQueue> queue) {
  if (!__atomic_load_n(&g_vt_sync_seq_committed, __ATOMIC_ACQUIRE))
    return;
  pthread_mutex_lock(&g_vt_sync_mutex);
  uint64_t committed = __atomic_load_n(&g_vt_sync_seq_committed, __ATOMIC_ACQUIRE);
  if (committed && g_vt_sync_event && g_vt_sync_event.device == queue.device)
    [queue waitForEvent:g_vt_sync_event value:committed];
  pthread_mutex_unlock(&g_vt_sync_mutex);
}

/* Zero-copy IOSurface -> MTLTexture GPU blit directly into Mullion's Y and UV Metal textures. */
static int vt_blit_iosurface_to_metal(
    struct wmt_vt_decoder *dec, CVPixelBufferRef pb, obj_handle_t dst_y_handle, obj_handle_t dst_uv_handle,
    uint32_t dst_slice, uint32_t out_width, uint32_t out_height
) {
  if (!dec->mtl_device || !dec->mtl_queue || !dst_y_handle || !dst_uv_handle)
    return 0;

  IOSurfaceRef surface = CVPixelBufferGetIOSurface(pb);
  if (!surface)
    return 0;

  @autoreleasepool {
    id<MTLTexture> dstY = (id<MTLTexture>)(uintptr_t)dst_y_handle;
    id<MTLTexture> dstUV = (id<MTLTexture>)(uintptr_t)dst_uv_handle;
    if (dst_slice >= dstY.arrayLength || dst_slice >= dstUV.arrayLength)
      return 0;

    size_t srcYW = IOSurfaceGetWidthOfPlane(surface, 0);
    size_t srcYH = IOSurfaceGetHeightOfPlane(surface, 0);
    size_t srcUVW = IOSurfaceGetWidthOfPlane(surface, 1);
    size_t srcUVH = IOSurfaceGetHeightOfPlane(surface, 1);
    if (srcYW == 0 || srcYH == 0 || srcUVW == 0 || srcUVH == 0)
      return 0;

    MTLTextureDescriptor *yDesc = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatR8Unorm
                                                                                     width:srcYW
                                                                                    height:srcYH
                                                                                 mipmapped:NO];
    yDesc.usage = MTLTextureUsageShaderRead;
    id<MTLTexture> srcY = [dec->mtl_device newTextureWithDescriptor:yDesc iosurface:surface plane:0];

    MTLTextureDescriptor *uvDesc = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRG8Unorm
                                                                                      width:srcUVW
                                                                                     height:srcUVH
                                                                                  mipmapped:NO];
    uvDesc.usage = MTLTextureUsageShaderRead;
    id<MTLTexture> srcUV = [dec->mtl_device newTextureWithDescriptor:uvDesc iosurface:surface plane:1];

    if (!srcY || !srcUV) {
      [srcY release];
      [srcUV release];
      return 0;
    }

    size_t copyYW = out_width < srcYW ? out_width : srcYW;
    size_t copyYH = out_height < srcYH ? out_height : srcYH;
    if (copyYW > dstY.width)
      copyYW = dstY.width;
    if (copyYH > dstY.height)
      copyYH = dstY.height;

    size_t copyUVW = (out_width / 2u) < srcUVW ? (out_width / 2u) : srcUVW;
    size_t copyUVH = (out_height / 2u) < srcUVH ? (out_height / 2u) : srcUVH;
    if (copyUVW > dstUV.width)
      copyUVW = dstUV.width;
    if (copyUVH > dstUV.height)
      copyUVH = dstUV.height;

    id<MTLCommandBuffer> cmdBuf = [dec->mtl_queue commandBuffer];
    uint64_t sync_seq = vt_sync_begin(dec->mtl_device, dec->mtl_queue, cmdBuf);
    id<MTLBlitCommandEncoder> blit = [cmdBuf blitCommandEncoder];
    [blit copyFromTexture:srcY
              sourceSlice:0
              sourceLevel:0
             sourceOrigin:MTLOriginMake(0, 0, 0)
               sourceSize:MTLSizeMake(copyYW, copyYH, 1)
                toTexture:dstY
         destinationSlice:dst_slice
         destinationLevel:0
        destinationOrigin:MTLOriginMake(0, 0, 0)];
    [blit copyFromTexture:srcUV
              sourceSlice:0
              sourceLevel:0
             sourceOrigin:MTLOriginMake(0, 0, 0)
               sourceSize:MTLSizeMake(copyUVW, copyUVH, 1)
                toTexture:dstUV
         destinationSlice:dst_slice
         destinationLevel:0
        destinationOrigin:MTLOriginMake(0, 0, 0)];
    [blit endEncoding];
    vt_sync_encode_signal(cmdBuf, sync_seq);
    if (vt_sync_mode() || !dec->inflight_sem) {
      [cmdBuf commit];
      vt_sync_mark_committed(sync_seq);
      [cmdBuf waitUntilCompleted];
    } else {
      dispatch_semaphore_t sem = dec->inflight_sem;
      dispatch_semaphore_wait(sem, DISPATCH_TIME_FOREVER);
      CVPixelBufferRetain(pb);
      [cmdBuf addCompletedHandler:^(id<MTLCommandBuffer> _cmd) {
        (void)_cmd;
        CVPixelBufferRelease(pb);
        dispatch_semaphore_signal(sem);
      }];
      [cmdBuf commit];
      vt_sync_mark_committed(sync_seq);
    }

    [srcY release];
    [srcUV release];
    return 1;
  }
}

obj_handle_t wmt_vt_video_decoder_create(obj_handle_t device, uint32_t width, uint32_t height, uint32_t codec) {
  if (codec > 2)
    return 0; /* 0 = H.264, 1 = HEVC, 2 = VP9 */
  struct wmt_vt_decoder *dec = (struct wmt_vt_decoder *)calloc(1, sizeof(*dec));
  if (!dec)
    return 0;
  dec->width = width;
  dec->height = height;
  dec->codec = codec;
  dec->inflight_sem = dispatch_semaphore_create(VT_MAX_INFLIGHT_BLITS);
  if (device) {
    @autoreleasepool {
      vt_resolve_device_and_queue(device, &dec->mtl_device, &dec->mtl_queue);
    }
  }
  return (obj_handle_t)(uintptr_t)dec;
}

void wmt_vt_video_decoder_destroy(obj_handle_t handle) {
  struct wmt_vt_decoder *dec = (struct wmt_vt_decoder *)(uintptr_t)handle;
  if (!dec)
    return;
  if (dec->inflight_sem) {
    for (int i = 0; i < VT_MAX_INFLIGHT_BLITS; i++)
      dispatch_semaphore_wait(dec->inflight_sem, DISPATCH_TIME_FOREVER);
    for (int i = 0; i < VT_MAX_INFLIGHT_BLITS; i++)
      dispatch_semaphore_signal(dec->inflight_sem);
    dispatch_release(dec->inflight_sem);
    dec->inflight_sem = NULL;
  }
  vt_decoder_reset_session(dec);
  @autoreleasepool {
    [dec->mtl_queue release];
    [dec->mtl_device release];
  }
  free(dec->avcc_buf);
  free(dec);
}

int32_t wmt_vt_video_decoder_decode(struct unixcall_wmtvideodecoder_decode *p) {
  struct wmt_vt_decoder *dec = (struct wmt_vt_decoder *)(uintptr_t)p->decoder;
  if (!dec || !p->pic_params.ptr || !p->slices.ptr || p->slice_count == 0 ||
      p->slice_stride < sizeof(struct wmt_dxva_slice_short) || !p->bitstream.ptr || p->bitstream_size == 0) {
    return -1;
  }
  if ((!p->dst_y_texture || !p->dst_uv_texture) && !p->out_nv12.ptr)
    return -1;

  uint8_t vps[160];
  uint8_t sps[300];
  uint8_t pps[600];
  size_t vps_len = 0, sps_len = 0, pps_len = 0;
  int vp9_show_frame = 1;
  OSStatus st = noErr;

  if (dec->codec == 2) {
    /* VP9 Profile 0: raw VP9 frame directly in bitstream buffer (DXVA_PicParams_VP9 header is 16 bytes prefix). */
    if (p->pic_params_size < 16)
      return -1;
    const uint8_t *pp_bytes = (const uint8_t *)p->pic_params.ptr;
    uint16_t vp9_flags = (uint16_t)pp_bytes[2] | ((uint16_t)pp_bytes[3] << 8);
    vp9_show_frame = (vp9_flags >> 1) & 1u;
    uint32_t vp9_w = 0, vp9_h = 0;
    memcpy(&vp9_w, pp_bytes + 4, 4);
    memcpy(&vp9_h, pp_bytes + 8, 4);
    if (vp9_w == 0)
      vp9_w = p->out_width;
    if (vp9_h == 0)
      vp9_h = p->out_height;
    st = vt_decoder_ensure_vp9_session(dec, vp9_w, vp9_h);
    if (st != noErr)
      return (int32_t)st;
  } else if (dec->codec == 1) {
    if (p->pic_params_size < sizeof(struct wmt_dxva_pic_params_hevc))
      return -1;
    const struct wmt_dxva_pic_params_hevc *pp = (const struct wmt_dxva_pic_params_hevc *)p->pic_params.ptr;
    vps_len = build_hevc_vps(pp, vps, sizeof(vps));
    sps_len = build_hevc_sps(pp, p->out_width, p->out_height, sps, sizeof(sps));
    pps_len = build_hevc_pps(pp, pps, sizeof(pps));
    if (vps_len == 0 || sps_len == 0 || pps_len == 0)
      return -2;
    st = vt_decoder_ensure_session(dec, vps, vps_len, sps, sps_len, pps, pps_len);
    if (st != noErr)
      return (int32_t)st;
  } else {
    if (p->pic_params_size < sizeof(struct wmt_dxva_pic_params_h264))
      return -1;
    const struct wmt_dxva_pic_params_h264 *pp = (const struct wmt_dxva_pic_params_h264 *)p->pic_params.ptr;
    const struct wmt_dxva_qmatrix_h264 *qm =
        (p->qmatrix.ptr && p->qmatrix_size >= sizeof(struct wmt_dxva_qmatrix_h264))
            ? (const struct wmt_dxva_qmatrix_h264 *)p->qmatrix.ptr
            : NULL;
    uint16_t bf = pp->wBitFields;
    uint32_t transform_8x8 = (bf >> 13) & 1u;
    uint8_t profile_idc =
        (transform_8x8 || qm != NULL || pp->second_chroma_qp_index_offset != pp->chroma_qp_index_offset)
            ? 100
            : (pp->entropy_coding_mode_flag ? 77 : 66);
    sps_len = build_h264_sps(pp, p->out_width, p->out_height, profile_idc, sps, sizeof(sps));
    pps_len = build_h264_pps(pp, qm, profile_idc, pps, sizeof(pps));
    if (sps_len == 0 || pps_len == 0)
      return -2;
    st = vt_decoder_ensure_session(dec, vps, vps_len, sps, sps_len, pps, pps_len);
    if (st != noErr)
      return (int32_t)st;
  }

  const uint8_t *bs = (const uint8_t *)p->bitstream.ptr;
  const uint8_t *slice_base = (const uint8_t *)p->slices.ptr;
  size_t needed = 0;

  if (dec->codec == 2) {
    needed = (size_t)p->bitstream_size;
  } else {
    for (uint32_t i = 0; i < p->slice_count; i++) {
      const struct wmt_dxva_slice_short *sl =
          (const struct wmt_dxva_slice_short *)(slice_base + (size_t)i * p->slice_stride);
      uint32_t off = sl->BSNALunitDataLocation;
      uint32_t len = sl->SliceBytesInBuffer;
      if (len == 0 || off >= p->bitstream_size)
        continue;
      if (len > p->bitstream_size - off)
        len = p->bitstream_size - off;

      const uint8_t *nal = bs + off;
      if (len >= 4 && nal[0] == 0 && nal[1] == 0 && nal[2] == 0 && nal[3] == 1) {
        nal += 4;
        len -= 4;
      } else if (len >= 3 && nal[0] == 0 && nal[1] == 0 && nal[2] == 1) {
        nal += 3;
        len -= 3;
      }
      if (len == 0)
        continue;

      if (dec->codec == 1) {
        uint8_t nal_type = (nal[0] >> 1) & 0x3Fu;
        if (nal_type > 21)
          continue;
      } else {
        uint8_t nal_type = nal[0] & 0x1Fu;
        if (nal_type < 1 || nal_type > 5)
          continue;
      }
      size_t add = (size_t)len + 4u;
      if (add > SIZE_MAX - needed)
        return -3;
      needed += add;
    }
  }

  if (needed == 0)
    return -4;

  if (needed > dec->avcc_cap) {
    uint8_t *nb = (uint8_t *)realloc(dec->avcc_buf, needed);
    if (!nb)
      return -3;
    dec->avcc_buf = nb;
    dec->avcc_cap = needed;
  }

  size_t avcc_len = 0;

  if (dec->codec == 2) {
    /* VP9: copy raw frame bytes from slice[0] (or full bitstream). */
    const struct wmt_dxva_slice_short *sl = (const struct wmt_dxva_slice_short *)slice_base;
    uint32_t off = sl->BSNALunitDataLocation;
    uint32_t len = sl->SliceBytesInBuffer;
    if (len == 0 || off >= p->bitstream_size) {
      off = 0;
      len = p->bitstream_size;
    } else if (len > p->bitstream_size - off) {
      len = p->bitstream_size - off;
    }
    memcpy(dec->avcc_buf, bs + off, len);
    avcc_len = len;
  } else {
    for (uint32_t i = 0; i < p->slice_count; i++) {
      const struct wmt_dxva_slice_short *sl =
          (const struct wmt_dxva_slice_short *)(slice_base + (size_t)i * p->slice_stride);
      uint32_t off = sl->BSNALunitDataLocation;
      uint32_t len = sl->SliceBytesInBuffer;
      if (len == 0 || off >= p->bitstream_size)
        continue;
      if (len > p->bitstream_size - off)
        len = p->bitstream_size - off;

      const uint8_t *nal = bs + off;
      if (len >= 4 && nal[0] == 0 && nal[1] == 0 && nal[2] == 0 && nal[3] == 1) {
        nal += 4;
        len -= 4;
      } else if (len >= 3 && nal[0] == 0 && nal[1] == 0 && nal[2] == 1) {
        nal += 3;
        len -= 3;
      }
      if (len == 0)
        continue;

      if (dec->codec == 1) {
        uint8_t nal_type = (nal[0] >> 1) & 0x3Fu;
        if (nal_type > 21)
          continue;
      } else {
        uint8_t nal_type = nal[0] & 0x1Fu;
        if (nal_type < 1 || nal_type > 5)
          continue;
      }

      dec->avcc_buf[avcc_len++] = (uint8_t)((len >> 24) & 0xFFu);
      dec->avcc_buf[avcc_len++] = (uint8_t)((len >> 16) & 0xFFu);
      dec->avcc_buf[avcc_len++] = (uint8_t)((len >> 8) & 0xFFu);
      dec->avcc_buf[avcc_len++] = (uint8_t)(len & 0xFFu);
      memcpy(dec->avcc_buf + avcc_len, nal, len);
      avcc_len += len;
    }
  }

  if (avcc_len == 0)
    return -4;

  CMBlockBufferRef block_buf = NULL;
  st = CMBlockBufferCreateWithMemoryBlock(
      kCFAllocatorDefault, dec->avcc_buf, avcc_len, kCFAllocatorNull, NULL, 0, avcc_len, 0, &block_buf
  );
  if (st != noErr)
    return (int32_t)st;

  CMSampleBufferRef sample_buf = NULL;
  size_t sample_size = avcc_len;
  st = CMSampleBufferCreateReady(
      kCFAllocatorDefault, block_buf, dec->format_desc, 1, 0, NULL, 1, &sample_size, &sample_buf
  );
  CFRelease(block_buf);
  if (st != noErr)
    return (int32_t)st;

  if (dec->last_pixel_buffer) {
    CVPixelBufferRelease(dec->last_pixel_buffer);
    dec->last_pixel_buffer = NULL;
  }
  dec->last_status = noErr;

  VTDecodeInfoFlags info_flags = 0;
  st = VTDecompressionSessionDecodeFrame(dec->session, sample_buf, 0, NULL, &info_flags);
  CFRelease(sample_buf);

  if (st != noErr) {
    if (dec->last_pixel_buffer) {
      CVPixelBufferRelease(dec->last_pixel_buffer);
      dec->last_pixel_buffer = NULL;
    }
    return (int32_t)st;
  }
  if (dec->last_status != noErr || !dec->last_pixel_buffer) {
    if (dec->codec == 2 && !vp9_show_frame && dec->last_status == noErr)
      return 0; /* Invisible VP9 alt-ref frame decoded into reference buffer only */
    OSStatus err = dec->last_status != noErr ? dec->last_status : -5;
    if (dec->last_pixel_buffer) {
      CVPixelBufferRelease(dec->last_pixel_buffer);
      dec->last_pixel_buffer = NULL;
    }
    return (int32_t)err;
  }

  CVPixelBufferRef pb = dec->last_pixel_buffer;
  dec->last_pixel_buffer = NULL;

  /* Fast path: zero-copy IOSurface -> MTLTexture GPU blit directly into Mullion's Metal textures. */
  if (p->dst_y_texture && p->dst_uv_texture &&
      vt_blit_iosurface_to_metal(dec, pb, p->dst_y_texture, p->dst_uv_texture, p->dst_slice, p->out_width,
                                 p->out_height)) {
    CVPixelBufferRelease(pb);
    return 0;
  }

  /* Fallback path: copy NV12 planes into caller-provided CPU buffer. */
  if (!p->out_nv12.ptr) {
    CVPixelBufferRelease(pb);
    return -6;
  }

  CVPixelBufferLockBaseAddress(pb, kCVPixelBufferLock_ReadOnly);

  uint8_t *dst_y = (uint8_t *)p->out_nv12.ptr;
  uint8_t *dst_uv = dst_y + (size_t)p->out_stride * p->out_height;

  const uint8_t *src_y = (const uint8_t *)CVPixelBufferGetBaseAddressOfPlane(pb, 0);
  size_t src_y_stride = CVPixelBufferGetBytesPerRowOfPlane(pb, 0);
  size_t src_y_w = CVPixelBufferGetWidthOfPlane(pb, 0);
  size_t src_y_h = CVPixelBufferGetHeightOfPlane(pb, 0);

  size_t copy_y_w = p->out_width < src_y_w ? p->out_width : src_y_w;
  size_t copy_y_h = p->out_height < src_y_h ? p->out_height : src_y_h;
  if (src_y) {
    for (size_t y = 0; y < copy_y_h; y++)
      memcpy(dst_y + y * p->out_stride, src_y + y * src_y_stride, copy_y_w);
  }

  const uint8_t *src_uv = (const uint8_t *)CVPixelBufferGetBaseAddressOfPlane(pb, 1);
  size_t src_uv_stride = CVPixelBufferGetBytesPerRowOfPlane(pb, 1);
  size_t src_uv_w = CVPixelBufferGetWidthOfPlane(pb, 1) * 2u;
  size_t src_uv_h = CVPixelBufferGetHeightOfPlane(pb, 1);

  size_t copy_uv_w = p->out_width < src_uv_w ? p->out_width : src_uv_w;
  size_t copy_uv_h = (p->out_height / 2u) < src_uv_h ? (p->out_height / 2u) : src_uv_h;
  if (src_uv) {
    for (size_t y = 0; y < copy_uv_h; y++)
      memcpy(dst_uv + y * p->out_stride, src_uv + y * src_uv_stride, copy_uv_w);
  }

  CVPixelBufferUnlockBaseAddress(pb, kCVPixelBufferLock_ReadOnly);
  CVPixelBufferRelease(pb);
  return 0;
}

/* ============================================================================
 * GPU VideoProcessorBlt (NV12 -> RGB / NV12 -> NV12 / RGB -> RGB) via Metal
 * ============================================================================ */

struct vp_uniforms {
  float uv_offset[2];
  float uv_scale[2];
  uint32_t flags; /* bit 0: bt709 (else bt601), bit 1: full_range (else studio) */
  uint32_t pad[3];
};

static const char *const kVideoProcessorMSL =
    "#include <metal_stdlib>\n"
    "using namespace metal;\n"
    "struct VPUniforms { float2 uv_offset; float2 uv_scale; uint flags; uint3 pad; };\n"
    "struct V2F { float4 pos [[position]]; float2 uv; };\n"
    "vertex V2F vp_vs(uint vid [[vertex_id]], constant VPUniforms &u [[buffer(0)]]) {\n"
    "  float2 p = float2((vid == 1) ? 3.0f : -1.0f, (vid == 2) ? -3.0f : 1.0f);\n"
    "  float2 tc = float2((p.x + 1.0f) * 0.5f, (1.0f - p.y) * 0.5f);\n"
    "  V2F o; o.pos = float4(p, 0.0f, 1.0f); o.uv = u.uv_offset + tc * u.uv_scale; return o;\n"
    "}\n"
    "fragment float4 vp_nv12_fs(V2F in [[stage_in]],\n"
    "                           texture2d<float> texY [[texture(0)]],\n"
    "                           texture2d<float> texUV [[texture(1)]],\n"
    "                           constant VPUniforms &u [[buffer(0)]]) {\n"
    "  constexpr sampler s(filter::linear, address::clamp_to_edge);\n"
    "  float y = texY.sample(s, in.uv).r;\n"
    "  float2 uv = texUV.sample(s, in.uv).rg;\n"
    "  bool bt709 = (u.flags & 1u) != 0u;\n"
    "  bool full_range = (u.flags & 2u) != 0u;\n"
    "  float Y = full_range ? y : (y - 16.0f / 255.0f) * (255.0f / 219.0f);\n"
    "  float Cb = full_range ? (uv.x - 0.5f) : (uv.x - 128.0f / 255.0f) * (255.0f / 224.0f);\n"
    "  float Cr = full_range ? (uv.y - 0.5f) : (uv.y - 128.0f / 255.0f) * (255.0f / 224.0f);\n"
    "  float3 rgb;\n"
    "  if (bt709) {\n"
    "    rgb = float3(Y + 1.5748f * Cr, Y - 0.187324f * Cb - 0.468124f * Cr, Y + 1.8556f * Cb);\n"
    "  } else {\n"
    "    rgb = float3(Y + 1.402f * Cr, Y - 0.344136f * Cb - 0.714136f * Cr, Y + 1.772f * Cb);\n"
    "  }\n"
    "  return float4(clamp(rgb, 0.0f, 1.0f), 1.0f);\n"
    "}\n"
    "fragment float4 vp_rgb_fs(V2F in [[stage_in]],\n"
    "                          texture2d<float> texSrc [[texture(0)]]) {\n"
    "  constexpr sampler s(filter::linear, address::clamp_to_edge);\n"
    "  return texSrc.sample(s, in.uv);\n"
    "}\n";

#define VP_PSO_CACHE_MAX 16

struct vp_pso_entry {
  id<MTLDevice> device;
  MTLPixelFormat format;
  int is_nv12;
  id<MTLRenderPipelineState> pso;
};

static pthread_mutex_t g_vp_mutex = PTHREAD_MUTEX_INITIALIZER;
static id<MTLDevice> g_vp_device = nil;
static id<MTLCommandQueue> g_vp_queue = nil;
static id<MTLLibrary> g_vp_lib = nil;
static struct vp_pso_entry g_vp_cache[VP_PSO_CACHE_MAX];
static int g_vp_cache_count = 0;

static id<MTLRenderPipelineState> vp_get_pipeline(id<MTLDevice> device, MTLPixelFormat format, int is_nv12) {
  pthread_mutex_lock(&g_vp_mutex);
  if (g_vp_device != device) {
    for (int i = 0; i < g_vp_cache_count; i++)
      [g_vp_cache[i].pso release];
    g_vp_cache_count = 0;
    [g_vp_lib release];
    g_vp_lib = nil;
    [g_vp_queue release];
    g_vp_queue = nil;
    g_vp_device = device;
  }

  for (int i = 0; i < g_vp_cache_count; i++) {
    if (g_vp_cache[i].format == format && g_vp_cache[i].is_nv12 == is_nv12) {
      id<MTLRenderPipelineState> pso = [g_vp_cache[i].pso retain];
      pthread_mutex_unlock(&g_vp_mutex);
      return pso;
    }
  }

  if (!g_vp_lib) {
    NSError *err = nil;
    NSString *src = [NSString stringWithUTF8String:kVideoProcessorMSL];
    g_vp_lib = [device newLibraryWithSource:src options:nil error:&err];
    if (!g_vp_lib) {
      pthread_mutex_unlock(&g_vp_mutex);
      return nil;
    }
  }

  id<MTLFunction> vs = [g_vp_lib newFunctionWithName:@"vp_vs"];
  id<MTLFunction> fs = [g_vp_lib newFunctionWithName:(is_nv12 ? @"vp_nv12_fs" : @"vp_rgb_fs")];
  if (!vs || !fs) {
    [vs release];
    [fs release];
    pthread_mutex_unlock(&g_vp_mutex);
    return nil;
  }

  MTLRenderPipelineDescriptor *desc = [[MTLRenderPipelineDescriptor alloc] init];
  desc.vertexFunction = vs;
  desc.fragmentFunction = fs;
  desc.colorAttachments[0].pixelFormat = format;

  NSError *err = nil;
  id<MTLRenderPipelineState> pso = [device newRenderPipelineStateWithDescriptor:desc error:&err];
  [desc release];
  [vs release];
  [fs release];

  if (pso && g_vp_cache_count < VP_PSO_CACHE_MAX) {
    g_vp_cache[g_vp_cache_count].device = device;
    g_vp_cache[g_vp_cache_count].format = format;
    g_vp_cache[g_vp_cache_count].is_nv12 = is_nv12;
    g_vp_cache[g_vp_cache_count].pso = [pso retain];
    g_vp_cache_count++;
  }
  pthread_mutex_unlock(&g_vp_mutex);
  return pso;
}

static id<MTLCommandQueue> vp_get_queue(id<MTLDevice> device) {
  pthread_mutex_lock(&g_vp_mutex);
  if (g_vp_device != device || !g_vp_queue) {
    if (g_vp_device != device) {
      for (int i = 0; i < g_vp_cache_count; i++)
        [g_vp_cache[i].pso release];
      g_vp_cache_count = 0;
      [g_vp_lib release];
      g_vp_lib = nil;
      g_vp_device = device;
    }
    [g_vp_queue release];
    g_vp_queue = [device newCommandQueue];
  }
  id<MTLCommandQueue> q = [g_vp_queue retain];
  pthread_mutex_unlock(&g_vp_mutex);
  return q;
}

static id<MTLTexture> vp_make_2d_view(id<MTLTexture> tex, uint32_t slice) {
  if (!tex)
    return nil;
  if (tex.textureType == MTLTextureType2D && slice == 0)
    return [tex retain];
  if (slice >= tex.arrayLength)
    return nil;
  return [tex newTextureViewWithPixelFormat:tex.pixelFormat
                                textureType:MTLTextureType2D
                                     levels:NSMakeRange(0, 1)
                                     slices:NSMakeRange(slice, 1)];
}

static dispatch_semaphore_t vp_get_inflight_sem(void) {
  static dispatch_once_t once;
  static dispatch_semaphore_t sem = NULL;
  dispatch_once(&once, ^{
    sem = dispatch_semaphore_create(VT_MAX_INFLIGHT_BLITS);
  });
  return sem;
}

static void vp_commit_cmdbuf(id<MTLCommandBuffer> cmdBuf, uint64_t sync_seq) {
  vt_sync_encode_signal(cmdBuf, sync_seq);
  if (vt_sync_mode()) {
    [cmdBuf commit];
    vt_sync_mark_committed(sync_seq);
    [cmdBuf waitUntilCompleted];
    return;
  }
  dispatch_semaphore_t sem = vp_get_inflight_sem();
  dispatch_semaphore_wait(sem, DISPATCH_TIME_FOREVER);
  [cmdBuf addCompletedHandler:^(id<MTLCommandBuffer> _cmd) {
    (void)_cmd;
    dispatch_semaphore_signal(sem);
  }];
  [cmdBuf commit];
  vt_sync_mark_committed(sync_seq);
}

int32_t wmt_vt_video_processor_blt(struct unixcall_wmtvideoprocessor_blt *p) {
  if (!p || !p->device || !p->src_y_texture || !p->dst_y_texture)
    return -1;

  @autoreleasepool {
    id obj = (id)(uintptr_t)p->device;
    id<MTLDevice> device = nil;
    id<MTLCommandQueue> queue = nil;
    if ([obj conformsToProtocol:@protocol(MTLCommandQueue)]) {
      queue = [(id<MTLCommandQueue>)obj retain];
      device = [queue device];
    } else {
      device = (id<MTLDevice>)obj;
      queue = vp_get_queue(device);
    }
    if (!device || !queue) {
      [queue release];
      return -3;
    }

    id<MTLTexture> srcY = (id<MTLTexture>)(uintptr_t)p->src_y_texture;
    id<MTLTexture> srcUV = p->src_uv_texture ? (id<MTLTexture>)(uintptr_t)p->src_uv_texture : nil;
    id<MTLTexture> dstY = (id<MTLTexture>)(uintptr_t)p->dst_y_texture;
    id<MTLTexture> dstUV = p->dst_uv_texture ? (id<MTLTexture>)(uintptr_t)p->dst_uv_texture : nil;

    uint32_t src_w = p->src_w ? p->src_w : (uint32_t)srcY.width;
    uint32_t src_h = p->src_h ? p->src_h : (uint32_t)srcY.height;
    uint32_t dst_w = p->dst_w ? p->dst_w : (uint32_t)dstY.width;
    uint32_t dst_h = p->dst_h ? p->dst_h : (uint32_t)dstY.height;

    if (p->src_x + src_w > srcY.width)
      src_w = (uint32_t)srcY.width > p->src_x ? (uint32_t)srcY.width - p->src_x : 0;
    if (p->src_y + src_h > srcY.height)
      src_h = (uint32_t)srcY.height > p->src_y ? (uint32_t)srcY.height - p->src_y : 0;
    if (p->dst_x + dst_w > dstY.width)
      dst_w = (uint32_t)dstY.width > p->dst_x ? (uint32_t)dstY.width - p->dst_x : 0;
    if (p->dst_y + dst_h > dstY.height)
      dst_h = (uint32_t)dstY.height > p->dst_y ? (uint32_t)dstY.height - p->dst_y : 0;
    if (src_w == 0 || src_h == 0 || dst_w == 0 || dst_h == 0) {
      [queue release];
      return -2;
    }

    /* Fast path: NV12 -> NV12 (same size) or same-format RGB -> RGB (same size) via direct GPU blit. */
    if (((srcUV && dstUV) || (!srcUV && !dstUV && srcY.pixelFormat == dstY.pixelFormat)) && src_w == dst_w &&
        src_h == dst_h) {
      id<MTLCommandBuffer> cmdBuf = [queue commandBuffer];
      uint64_t sync_seq = vt_sync_begin(device, queue, cmdBuf);
      id<MTLBlitCommandEncoder> blit = [cmdBuf blitCommandEncoder];
      [blit copyFromTexture:srcY
                sourceSlice:p->src_slice
                sourceLevel:0
               sourceOrigin:MTLOriginMake(p->src_x, p->src_y, 0)
                 sourceSize:MTLSizeMake(src_w, src_h, 1)
                  toTexture:dstY
           destinationSlice:p->dst_slice
           destinationLevel:0
          destinationOrigin:MTLOriginMake(p->dst_x, p->dst_y, 0)];
      if (srcUV && dstUV) {
        uint32_t uv_w = src_w / 2u;
        uint32_t uv_h = src_h / 2u;
        if (uv_w > 0 && uv_h > 0) {
          [blit copyFromTexture:srcUV
                    sourceSlice:p->src_slice
                    sourceLevel:0
                   sourceOrigin:MTLOriginMake(p->src_x / 2u, p->src_y / 2u, 0)
                     sourceSize:MTLSizeMake(uv_w, uv_h, 1)
                      toTexture:dstUV
               destinationSlice:p->dst_slice
               destinationLevel:0
              destinationOrigin:MTLOriginMake(p->dst_x / 2u, p->dst_y / 2u, 0)];
        }
      }
      [blit endEncoding];
      vp_commit_cmdbuf(cmdBuf, sync_seq);
      [queue release];
      return 0;
    }

    /* Render pass path: NV12 -> RGB or scaled RGB -> RGB. */
    if (dstUV) {
      [queue release];
      return -4;
    }

    int is_nv12 = (srcUV != nil) ? 1 : 0;
    id<MTLRenderPipelineState> pso = vp_get_pipeline(device, dstY.pixelFormat, is_nv12);
    if (!pso) {
      [queue release];
      return -5;
    }

    id<MTLTexture> srcYView = vp_make_2d_view(srcY, p->src_slice);
    id<MTLTexture> srcUVView = is_nv12 ? vp_make_2d_view(srcUV, p->src_slice) : nil;
    id<MTLTexture> dstView = vp_make_2d_view(dstY, p->dst_slice);
    if (!srcYView || (is_nv12 && !srcUVView) || !dstView) {
      [srcYView release];
      [srcUVView release];
      [dstView release];
      [pso release];
      [queue release];
      return -6;
    }

    MTLRenderPassDescriptor *rpd = [MTLRenderPassDescriptor renderPassDescriptor];
    rpd.colorAttachments[0].texture = dstView;
    rpd.colorAttachments[0].loadAction =
        (p->dst_x == 0 && p->dst_y == 0 && dst_w == dstY.width && dst_h == dstY.height) ? MTLLoadActionDontCare
                                                                                        : MTLLoadActionLoad;
    rpd.colorAttachments[0].storeAction = MTLStoreActionStore;

    struct vp_uniforms u = {
        .uv_offset = {(float)p->src_x / (float)srcY.width, (float)p->src_y / (float)srcY.height},
        .uv_scale = {(float)src_w / (float)srcY.width, (float)src_h / (float)srcY.height},
        .flags = p->flags,
        .pad = {0, 0, 0},
    };

    id<MTLCommandBuffer> cmdBuf = [queue commandBuffer];
    uint64_t sync_seq = vt_sync_begin(device, queue, cmdBuf);
    id<MTLRenderCommandEncoder> enc = [cmdBuf renderCommandEncoderWithDescriptor:rpd];
    [enc setRenderPipelineState:pso];
    MTLViewport vp = {(double)p->dst_x, (double)p->dst_y, (double)dst_w, (double)dst_h, 0.0, 1.0};
    [enc setViewport:vp];
    [enc setVertexBytes:&u length:sizeof(u) atIndex:0];
    [enc setFragmentBytes:&u length:sizeof(u) atIndex:0];
    [enc setFragmentTexture:srcYView atIndex:0];
    if (is_nv12)
      [enc setFragmentTexture:srcUVView atIndex:1];
    [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
    [enc endEncoding];
    vp_commit_cmdbuf(cmdBuf, sync_seq);

    [srcYView release];
    [srcUVView release];
    [dstView release];
    [pso release];
    [queue release];
    return 0;
  }
}
