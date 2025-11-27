/*
 * H.264 Video Encoder + MP4 Container (1280x720 HD)
 * 複数フレームのアニメーションをH.264でエンコードしMP4で出力
 * libcのみ使用、自作インタープリター用
 * ストリーミング方式：各フレームを直接出力
 */

// ============================================================
// グローバル変数
// ============================================================

int g_width;
int g_height;
int g_mb_width;
int g_mb_height;
int g_fps;
int g_num_frames;

// フレームデータ (1280x720)
// Y: 1280*720 = 921600
// U: 640*360 = 230400
// V: 640*360 = 230400
int g_frame_y[921600];
int g_frame_u[230400];
int g_frame_v[230400];

// H.264 NALユニットバッファ
int g_sps[32];
int g_sps_len;
int g_pps[32];
int g_pps_len;

// ビットストリーム
int g_bitbuf;
int g_bitpos;

// 出力バッファ（moov用）
int g_moov_buf[100000];
int g_moov_pos;

// フレームサイズ（全フレーム同じ）
int g_frame_nal_size;

// ============================================================
// 直接出力
// ============================================================

int out_byte(int val) {
    putchar(val & 255);
    return 0;
}

int out_be16(int val) {
    out_byte((val >> 8) & 255);
    out_byte(val & 255);
    return 0;
}

int out_be32(int val) {
    out_byte((val >> 24) & 255);
    out_byte((val >> 16) & 255);
    out_byte((val >> 8) & 255);
    out_byte(val & 255);
    return 0;
}

int out_type(int c1, int c2, int c3, int c4) {
    out_byte(c1);
    out_byte(c2);
    out_byte(c3);
    out_byte(c4);
    return 0;
}

// ============================================================
// バッファ出力（moov用）
// ============================================================

int buf_byte(int val) {
    g_moov_buf[g_moov_pos] = val & 255;
    g_moov_pos = g_moov_pos + 1;
    return 0;
}

int buf_be16(int val) {
    buf_byte((val >> 8) & 255);
    buf_byte(val & 255);
    return 0;
}

int buf_be32(int val) {
    buf_byte((val >> 24) & 255);
    buf_byte((val >> 16) & 255);
    buf_byte((val >> 8) & 255);
    buf_byte(val & 255);
    return 0;
}

int buf_type(int c1, int c2, int c3, int c4) {
    buf_byte(c1);
    buf_byte(c2);
    buf_byte(c3);
    buf_byte(c4);
    return 0;
}

int buf_bytes(int data[], int len) {
    int i;
    i = 0;
    while (i < len) {
        buf_byte(data[i]);
        i = i + 1;
    }
    return 0;
}

// ============================================================
// ビットストリーム操作（直接出力）
// ============================================================

int bs_init() {
    g_bitbuf = 0;
    g_bitpos = 0;
    return 0;
}

int bs_flush() {
    if (g_bitpos > 0) {
        while (g_bitpos < 8) {
            g_bitbuf = g_bitbuf << 1;
            g_bitpos = g_bitpos + 1;
        }
        out_byte(g_bitbuf);
        g_bitbuf = 0;
        g_bitpos = 0;
    }
    return 0;
}

int bs_put_bit(int bit) {
    g_bitbuf = (g_bitbuf << 1) | (bit & 1);
    g_bitpos = g_bitpos + 1;
    if (g_bitpos == 8) {
        out_byte(g_bitbuf);
        g_bitbuf = 0;
        g_bitpos = 0;
    }
    return 0;
}

int bs_put_bits(int val, int n) {
    int i;
    int mask;
    i = n - 1;
    while (i >= 0) {
        mask = 1 << i;
        if ((val & mask) != 0) {
            bs_put_bit(1);
        } else {
            bs_put_bit(0);
        }
        i = i - 1;
    }
    return 0;
}

int bs_byte_align() {
    if (g_bitpos > 0) {
        while (g_bitpos < 8) {
            bs_put_bit(0);
        }
    }
    return 0;
}

int bs_put_byte(int val) {
    bs_byte_align();
    out_byte(val & 255);
    return 0;
}

int bs_put_ue(int val) {
    int tmp;
    int zeros;
    int v;
    v = val + 1;
    tmp = v;
    zeros = 0;
    while (tmp > 1) {
        tmp = tmp >> 1;
        zeros = zeros + 1;
    }
    tmp = 0;
    while (tmp < zeros) {
        bs_put_bit(0);
        tmp = tmp + 1;
    }
    bs_put_bits(v, zeros + 1);
    return 0;
}

int bs_put_se(int val) {
    int coded;
    if (val <= 0) {
        coded = (-val) * 2;
    } else {
        coded = val * 2 - 1;
    }
    bs_put_ue(coded);
    return 0;
}

// ============================================================
// ビットストリーム（バッファ用）
// ============================================================

int g_buf_bitbuf;
int g_buf_bitpos;
int g_buf_nal[100];
int g_buf_nal_pos;

int bs_buf_init() {
    g_buf_bitbuf = 0;
    g_buf_bitpos = 0;
    g_buf_nal_pos = 0;
    return 0;
}

int bs_buf_put_bit(int bit) {
    g_buf_bitbuf = (g_buf_bitbuf << 1) | (bit & 1);
    g_buf_bitpos = g_buf_bitpos + 1;
    if (g_buf_bitpos == 8) {
        g_buf_nal[g_buf_nal_pos] = g_buf_bitbuf;
        g_buf_nal_pos = g_buf_nal_pos + 1;
        g_buf_bitbuf = 0;
        g_buf_bitpos = 0;
    }
    return 0;
}

int bs_buf_put_bits(int val, int n) {
    int i;
    int mask;
    i = n - 1;
    while (i >= 0) {
        mask = 1 << i;
        if ((val & mask) != 0) {
            bs_buf_put_bit(1);
        } else {
            bs_buf_put_bit(0);
        }
        i = i - 1;
    }
    return 0;
}

int bs_buf_byte_align() {
    while (g_buf_bitpos != 0) {
        bs_buf_put_bit(0);
    }
    return 0;
}

int bs_buf_put_byte(int val) {
    bs_buf_byte_align();
    g_buf_nal[g_buf_nal_pos] = val & 255;
    g_buf_nal_pos = g_buf_nal_pos + 1;
    return 0;
}

int bs_buf_put_ue(int val) {
    int tmp;
    int zeros;
    int v;
    v = val + 1;
    tmp = v;
    zeros = 0;
    while (tmp > 1) {
        tmp = tmp >> 1;
        zeros = zeros + 1;
    }
    tmp = 0;
    while (tmp < zeros) {
        bs_buf_put_bit(0);
        tmp = tmp + 1;
    }
    bs_buf_put_bits(v, zeros + 1);
    return 0;
}

int bs_buf_put_se(int val) {
    int coded;
    if (val <= 0) {
        coded = (-val) * 2;
    } else {
        coded = val * 2 - 1;
    }
    bs_buf_put_ue(coded);
    return 0;
}

// ============================================================
// H.264 SPS/PPS生成
// ============================================================

int h264_write_sps() {
    int i;
    bs_buf_init();

    // NAL header: nal_ref_idc=3, nal_unit_type=7 (SPS)
    bs_buf_put_byte(103);  // 0x67

    // profile_idc = 66 (Baseline)
    bs_buf_put_bits(66, 8);
    // constraint_set0_flag=1, constraint_set1_flag=1, others=0
    bs_buf_put_bits(192, 8);  // 0xC0
    // level_idc = 31 (for 720p)
    bs_buf_put_bits(31, 8);
    // seq_parameter_set_id = 0
    bs_buf_put_ue(0);
    // log2_max_frame_num_minus4 = 0 (max_frame_num = 16)
    bs_buf_put_ue(0);
    // pic_order_cnt_type = 2
    bs_buf_put_ue(2);
    // max_num_ref_frames = 1
    bs_buf_put_ue(1);
    // gaps_in_frame_num_allowed_flag = 0
    bs_buf_put_bit(0);
    // pic_width_in_mbs_minus1 = 79 (80 MBs = 1280 pixels)
    bs_buf_put_ue(g_mb_width - 1);
    // pic_height_in_map_units_minus1 = 44 (45 MBs = 720 pixels)
    bs_buf_put_ue(g_mb_height - 1);
    // frame_mbs_only_flag = 1
    bs_buf_put_bit(1);
    // direct_8x8_inference_flag = 1
    bs_buf_put_bit(1);
    // frame_cropping_flag = 0
    bs_buf_put_bit(0);
    // vui_parameters_present_flag = 0
    bs_buf_put_bit(0);

    // rbsp_trailing_bits
    bs_buf_put_bit(1);
    bs_buf_byte_align();

    // コピー
    g_sps_len = g_buf_nal_pos;
    i = 0;
    while (i < g_buf_nal_pos) {
        g_sps[i] = g_buf_nal[i];
        i = i + 1;
    }
    return 0;
}

int h264_write_pps() {
    int i;
    bs_buf_init();

    // NAL header: nal_ref_idc=3, nal_unit_type=8 (PPS)
    bs_buf_put_byte(104);  // 0x68

    // pic_parameter_set_id = 0
    bs_buf_put_ue(0);
    // seq_parameter_set_id = 0
    bs_buf_put_ue(0);
    // entropy_coding_mode_flag = 0 (CAVLC)
    bs_buf_put_bit(0);
    // bottom_field_pic_order_in_frame_present_flag = 0
    bs_buf_put_bit(0);
    // num_slice_groups_minus1 = 0
    bs_buf_put_ue(0);
    // num_ref_idx_l0_default_active_minus1 = 0
    bs_buf_put_ue(0);
    // num_ref_idx_l1_default_active_minus1 = 0
    bs_buf_put_ue(0);
    // weighted_pred_flag = 0
    bs_buf_put_bit(0);
    // weighted_bipred_idc = 0
    bs_buf_put_bits(0, 2);
    // pic_init_qp_minus26 = 0
    bs_buf_put_se(0);
    // pic_init_qs_minus26 = 0
    bs_buf_put_se(0);
    // chroma_qp_index_offset = 0
    bs_buf_put_se(0);
    // deblocking_filter_control_present_flag = 0
    bs_buf_put_bit(0);
    // constrained_intra_pred_flag = 0
    bs_buf_put_bit(0);
    // redundant_pic_cnt_present_flag = 0
    bs_buf_put_bit(0);

    // rbsp_trailing_bits
    bs_buf_put_bit(1);
    bs_buf_byte_align();

    // コピー
    g_pps_len = g_buf_nal_pos;
    i = 0;
    while (i < g_buf_nal_pos) {
        g_pps[i] = g_buf_nal[i];
        i = i + 1;
    }
    return 0;
}

// ============================================================
// フレーム生成（アニメーション）
// ============================================================

int generate_frame(int frame_idx) {
    int x;
    int y;
    int cx;
    int cy;
    int dx;
    int dy;
    int dist;
    int val;
    int idx;
    int radius;
    int ux;
    int uy;

    // 中心が動く円のアニメーション
    // frame_idx: 0 to num_frames-1
    // 円は左から右に移動
    radius = 100;
    cx = 100 + (frame_idx * (g_width - 200) / (g_num_frames - 1));
    cy = g_height / 2;

    // Yプレーン
    y = 0;
    while (y < g_height) {
        x = 0;
        while (x < g_width) {
            dx = x - cx;
            dy = y - cy;
            dist = dx * dx + dy * dy;

            if (dist < radius * radius) {
                // 円の中は白
                val = 235;
            } else {
                // 背景はグラデーション
                val = 16 + (x * 200 / g_width);
            }

            g_frame_y[y * g_width + x] = val;
            x = x + 1;
        }
        y = y + 1;
    }

    // U/Vプレーン
    y = 0;
    while (y < g_height / 2) {
        x = 0;
        while (x < g_width / 2) {
            idx = y * (g_width / 2) + x;

            // 対応するYの位置
            ux = x * 2 + 1;
            uy = y * 2 + 1;
            dx = ux - cx;
            dy = uy - cy;
            dist = dx * dx + dy * dy;

            if (dist < radius * radius) {
                // 円の中は青
                g_frame_u[idx] = 200;
                g_frame_v[idx] = 80;
            } else {
                // 背景はニュートラル
                g_frame_u[idx] = 128;
                g_frame_v[idx] = 128;
            }
            x = x + 1;
        }
        y = y + 1;
    }

    return 0;
}

// ============================================================
// H.264 IDRスライス出力 (I_PCMモード)
// ============================================================

int h264_write_idr_slice_header(int frame_num) {
    bs_init();

    // NAL header: nal_ref_idc=3, nal_unit_type=5 (IDR)
    out_byte(101);  // 0x65

    // Slice header
    // first_mb_in_slice = 0
    bs_put_ue(0);
    // slice_type = 7 (I slice)
    bs_put_ue(7);
    // pic_parameter_set_id = 0
    bs_put_ue(0);
    // frame_num (4 bits)
    bs_put_bits(frame_num & 15, 4);
    // idr_pic_id
    bs_put_ue(frame_num & 15);
    // dec_ref_pic_marking
    bs_put_bit(0);  // no_output_of_prior_pics_flag
    bs_put_bit(0);  // long_term_reference_flag
    // slice_qp_delta = 0
    bs_put_se(0);

    return 0;
}

int h264_write_macroblock_ipcm(int mb_x, int mb_y) {
    int x;
    int y;
    int base_x;
    int base_y;
    int idx;
    int ux;
    int uy;

    // mb_type = 25 (I_PCM)
    bs_put_ue(25);

    // byte align
    bs_byte_align();

    // Luma samples (16x16 = 256)
    base_x = mb_x * 16;
    base_y = mb_y * 16;
    y = 0;
    while (y < 16) {
        x = 0;
        while (x < 16) {
            idx = (base_y + y) * g_width + (base_x + x);
            out_byte(g_frame_y[idx]);
            x = x + 1;
        }
        y = y + 1;
    }

    // Chroma Cb samples (8x8 = 64)
    ux = mb_x * 8;
    uy = mb_y * 8;
    y = 0;
    while (y < 8) {
        x = 0;
        while (x < 8) {
            idx = (uy + y) * (g_width / 2) + (ux + x);
            out_byte(g_frame_u[idx]);
            x = x + 1;
        }
        y = y + 1;
    }

    // Chroma Cr samples (8x8 = 64)
    y = 0;
    while (y < 8) {
        x = 0;
        while (x < 8) {
            idx = (uy + y) * (g_width / 2) + (ux + x);
            out_byte(g_frame_v[idx]);
            x = x + 1;
        }
        y = y + 1;
    }

    return 0;
}

int h264_write_idr_frame(int frame_num) {
    int mb_x;
    int mb_y;

    // スライスヘッダー
    h264_write_idr_slice_header(frame_num);

    // 全マクロブロック
    mb_y = 0;
    while (mb_y < g_mb_height) {
        mb_x = 0;
        while (mb_x < g_mb_width) {
            h264_write_macroblock_ipcm(mb_x, mb_y);
            mb_x = mb_x + 1;
        }
        mb_y = mb_y + 1;
    }

    // rbsp_trailing_bits
    bs_put_bit(1);
    bs_byte_align();

    return 0;
}

// ============================================================
// フレームサイズ計算
// ============================================================

int calc_frame_nal_size() {
    int size;
    int num_mbs;

    // NALヘッダー: 1バイト
    // スライスヘッダー: 約4バイト (ue/se符号化)
    // 各マクロブロック: ue(25) + align + 384バイト
    //   ue(25) = 9ビット → 約2バイト/MB (ただし最初のMBのみアライメント違う)
    // 実際には全MBのue(25)が連続し、各MBの後にbyte_alignとピクセルデータ

    num_mbs = g_mb_width * g_mb_height;

    // 概算: 1 (NAL) + 4 (slice header) + num_mbs * (2 + 384) + 1 (trailing)
    // より正確には: 1 + 4 + num_mbs * 386 + 1
    // ただしI_PCMはbyte_alignするので、ue(25)の後必ず整数バイトになる
    // ue(25) = 9ビット、byte_alignで8ビットになる可能性→2バイト

    // 簡略化: 1フレーム = 1 + 5 + num_mbs * (2 + 384)
    size = 1 + 5 + num_mbs * 386;

    return size;
}

// ============================================================
// MP4ボックス作成（バッファへ）
// ============================================================

int write_ftyp_buf() {
    buf_be32(20);
    buf_type(102, 116, 121, 112);  // "ftyp"
    buf_type(105, 115, 111, 109);  // "isom"
    buf_be32(512);
    buf_type(105, 115, 111, 109);  // "isom"
    return 0;
}

int write_mvhd_buf() {
    int duration;
    duration = g_num_frames;

    buf_be32(108);
    buf_type(109, 118, 104, 100);  // "mvhd"
    buf_be32(0);
    buf_be32(0);
    buf_be32(0);
    buf_be32(g_fps);
    buf_be32(duration);
    buf_be32(65536);
    buf_be16(256);
    buf_be16(0);
    buf_be32(0);
    buf_be32(0);
    // matrix
    buf_be32(65536);
    buf_be32(0);
    buf_be32(0);
    buf_be32(0);
    buf_be32(65536);
    buf_be32(0);
    buf_be32(0);
    buf_be32(0);
    buf_be32(1073741824);
    // pre_defined
    buf_be32(0);
    buf_be32(0);
    buf_be32(0);
    buf_be32(0);
    buf_be32(0);
    buf_be32(0);
    buf_be32(2);
    return 0;
}

int write_tkhd_buf() {
    int duration;
    duration = g_num_frames;

    buf_be32(92);
    buf_type(116, 107, 104, 100);  // "tkhd"
    buf_byte(0);
    buf_byte(0);
    buf_byte(0);
    buf_byte(3);
    buf_be32(0);
    buf_be32(0);
    buf_be32(1);
    buf_be32(0);
    buf_be32(duration);
    buf_be32(0);
    buf_be32(0);
    buf_be16(0);
    buf_be16(0);
    buf_be16(0);
    buf_be16(0);
    // matrix
    buf_be32(65536);
    buf_be32(0);
    buf_be32(0);
    buf_be32(0);
    buf_be32(65536);
    buf_be32(0);
    buf_be32(0);
    buf_be32(0);
    buf_be32(1073741824);
    buf_be32(g_width << 16);
    buf_be32(g_height << 16);
    return 0;
}

int write_mdhd_buf() {
    int duration;
    duration = g_num_frames;

    buf_be32(32);
    buf_type(109, 100, 104, 100);  // "mdhd"
    buf_be32(0);
    buf_be32(0);
    buf_be32(0);
    buf_be32(g_fps);
    buf_be32(duration);
    buf_be16(21956);
    buf_be16(0);
    return 0;
}

int write_hdlr_buf() {
    buf_be32(33);
    buf_type(104, 100, 108, 114);  // "hdlr"
    buf_be32(0);
    buf_be32(0);
    buf_type(118, 105, 100, 101);  // "vide"
    buf_be32(0);
    buf_be32(0);
    buf_be32(0);
    buf_byte(0);
    return 0;
}

int write_vmhd_buf() {
    buf_be32(20);
    buf_type(118, 109, 104, 100);  // "vmhd"
    buf_be32(1);
    buf_be16(0);
    buf_be16(0);
    buf_be16(0);
    buf_be16(0);
    return 0;
}

int write_dinf_buf() {
    buf_be32(36);
    buf_type(100, 105, 110, 102);  // "dinf"
    buf_be32(28);
    buf_type(100, 114, 101, 102);  // "dref"
    buf_be32(0);
    buf_be32(1);
    buf_be32(12);
    buf_type(117, 114, 108, 32);  // "url "
    buf_be32(1);
    return 0;
}

int write_stsd_buf() {
    int avc1_size;
    int avcc_size;
    int stsd_size;
    int i;

    avcc_size = 8 + 11 + g_sps_len + g_pps_len;
    avc1_size = 86 + avcc_size;
    stsd_size = 8 + 8 + avc1_size;

    buf_be32(stsd_size);
    buf_type(115, 116, 115, 100);  // "stsd"
    buf_be32(0);
    buf_be32(1);

    // avc1
    buf_be32(avc1_size);
    buf_type(97, 118, 99, 49);  // "avc1"
    buf_be32(0);
    buf_be16(0);
    buf_be16(1);
    buf_be16(0);
    buf_be16(0);
    buf_be32(0);
    buf_be32(0);
    buf_be32(0);
    buf_be16(g_width);
    buf_be16(g_height);
    buf_be32(4718592);
    buf_be32(4718592);
    buf_be32(0);
    buf_be16(1);
    i = 0;
    while (i < 32) {
        buf_byte(0);
        i = i + 1;
    }
    buf_be16(24);
    buf_be16(-1);

    // avcC
    buf_be32(avcc_size);
    buf_type(97, 118, 99, 67);  // "avcC"
    buf_byte(1);
    buf_byte(66);
    buf_byte(192);
    buf_byte(31);
    buf_byte(255);
    buf_byte(225);
    buf_be16(g_sps_len);
    buf_bytes(g_sps, g_sps_len);
    buf_byte(1);
    buf_be16(g_pps_len);
    buf_bytes(g_pps, g_pps_len);

    return stsd_size;
}

int write_stts_buf() {
    buf_be32(24);
    buf_type(115, 116, 116, 115);  // "stts"
    buf_be32(0);
    buf_be32(1);
    buf_be32(g_num_frames);
    buf_be32(1);
    return 0;
}

int write_stsc_buf() {
    buf_be32(28);
    buf_type(115, 116, 115, 99);  // "stsc"
    buf_be32(0);
    buf_be32(1);
    buf_be32(1);
    buf_be32(1);  // 1 sample per chunk
    buf_be32(1);
    return 0;
}

int write_stsz_buf() {
    int size;
    int i;
    int sample_size;

    // 各フレームのサイズ = NALサイズ + 4 (長さプレフィックス)
    sample_size = g_frame_nal_size + 4;

    size = 20 + 4 * g_num_frames;

    buf_be32(size);
    buf_type(115, 116, 115, 122);  // "stsz"
    buf_be32(0);
    buf_be32(0);  // variable size
    buf_be32(g_num_frames);

    i = 0;
    while (i < g_num_frames) {
        buf_be32(sample_size);
        i = i + 1;
    }

    return 0;
}

int write_stco_buf(int mdat_offset) {
    int size;
    int i;
    int offset;
    int sample_size;

    sample_size = g_frame_nal_size + 4;

    size = 16 + 4 * g_num_frames;

    buf_be32(size);
    buf_type(115, 116, 99, 111);  // "stco"
    buf_be32(0);
    buf_be32(g_num_frames);

    offset = mdat_offset + 8;  // mdat header
    i = 0;
    while (i < g_num_frames) {
        buf_be32(offset);
        offset = offset + sample_size;
        i = i + 1;
    }

    return 0;
}

int calc_stbl_size() {
    int stsd_size;
    int stts_size;
    int stsc_size;
    int stsz_size;
    int stco_size;

    stsd_size = 8 + 8 + 86 + 8 + 11 + g_sps_len + g_pps_len;
    stts_size = 24;
    stsc_size = 28;
    stsz_size = 20 + 4 * g_num_frames;
    stco_size = 16 + 4 * g_num_frames;

    return 8 + stsd_size + stts_size + stsc_size + stsz_size + stco_size;
}

int write_stbl_buf(int mdat_offset) {
    int stbl_size;

    stbl_size = calc_stbl_size();

    buf_be32(stbl_size);
    buf_type(115, 116, 98, 108);  // "stbl"

    write_stsd_buf();
    write_stts_buf();
    write_stsc_buf();
    write_stsz_buf();
    write_stco_buf(mdat_offset);

    return 0;
}

int calc_minf_size() {
    return 8 + 20 + 36 + calc_stbl_size();
}

int write_minf_buf(int mdat_offset) {
    int minf_size;

    minf_size = calc_minf_size();

    buf_be32(minf_size);
    buf_type(109, 105, 110, 102);  // "minf"

    write_vmhd_buf();
    write_dinf_buf();
    write_stbl_buf(mdat_offset);

    return 0;
}

int calc_mdia_size() {
    return 8 + 32 + 33 + calc_minf_size();
}

int write_mdia_buf(int mdat_offset) {
    int mdia_size;

    mdia_size = calc_mdia_size();

    buf_be32(mdia_size);
    buf_type(109, 100, 105, 97);  // "mdia"

    write_mdhd_buf();
    write_hdlr_buf();
    write_minf_buf(mdat_offset);

    return 0;
}

int calc_trak_size() {
    return 8 + 92 + calc_mdia_size();
}

int write_trak_buf(int mdat_offset) {
    int trak_size;

    trak_size = calc_trak_size();

    buf_be32(trak_size);
    buf_type(116, 114, 97, 107);  // "trak"

    write_tkhd_buf();
    write_mdia_buf(mdat_offset);

    return 0;
}

int calc_moov_size() {
    return 8 + 108 + calc_trak_size();
}

int write_moov_buf(int mdat_offset) {
    int moov_size;

    moov_size = calc_moov_size();

    buf_be32(moov_size);
    buf_type(109, 111, 111, 118);  // "moov"

    write_mvhd_buf();
    write_trak_buf(mdat_offset);

    return 0;
}

// ============================================================
// メイン
// ============================================================

int main() {
    int i;
    int f;
    int ftyp_size;
    int moov_size;
    int mdat_offset;
    int mdat_size;
    int sample_size;

    // 設定
    g_width = 1280;
    g_height = 720;
    g_mb_width = 80;   // 1280 / 16
    g_mb_height = 45;  // 720 / 16
    g_fps = 10;
    g_num_frames = 30;

    // SPS/PPS生成
    h264_write_sps();
    h264_write_pps();

    // フレームNALサイズを計算
    g_frame_nal_size = calc_frame_nal_size();

    // サイズ計算
    ftyp_size = 20;
    moov_size = calc_moov_size();
    mdat_offset = ftyp_size + moov_size;

    sample_size = g_frame_nal_size + 4;
    mdat_size = 8 + g_num_frames * sample_size;

    // ftyp をバッファに書き込み
    g_moov_pos = 0;
    write_ftyp_buf();

    // moov をバッファに書き込み
    write_moov_buf(mdat_offset);

    // ftyp + moov を出力
    i = 0;
    while (i < g_moov_pos) {
        out_byte(g_moov_buf[i]);
        i = i + 1;
    }

    // mdat ヘッダーを出力
    out_be32(mdat_size);
    out_type(109, 100, 97, 116);  // "mdat"

    // 各フレームをエンコードして出力
    f = 0;
    while (f < g_num_frames) {
        // フレーム生成
        generate_frame(f);

        // NAL長を出力 (4バイト)
        out_be32(g_frame_nal_size);

        // IDRフレームを出力
        h264_write_idr_frame(f);

        f = f + 1;
    }

    return 0;
}
