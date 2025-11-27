/*
 * Minimal H.264 Encoder - I_PCM Mode
 * 最小限H.264エンコーダー（I_PCMモード使用）
 *
 * - Baseline Profile, Level 3.0
 * - I-frames only (I_PCM mode - uncompressed)
 * - 出力: H.264 Annex B bitstream
 */

// ============================================================
// グローバル変数
// ============================================================

int g_width;
int g_height;
int g_mb_width;
int g_mb_height;
int g_qp;

// ビットストリーム
int g_bitbuf;
int g_bitpos;
int g_outbuf[100000];
int g_outpos;

// フレームデータ
int g_frame_y[4096];
int g_frame_u[1024];
int g_frame_v[1024];

// ============================================================
// ビットストリーム操作
// ============================================================

int bs_init() {
    g_bitbuf = 0;
    g_bitpos = 0;
    g_outpos = 0;
    return 0;
}

int bs_put_bit(int bit) {
    g_bitbuf = (g_bitbuf << 1) | (bit & 1);
    g_bitpos = g_bitpos + 1;
    if (g_bitpos == 8) {
        g_outbuf[g_outpos] = g_bitbuf;
        g_outpos = g_outpos + 1;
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
    while (g_bitpos != 0) {
        bs_put_bit(0);
    }
    return 0;
}

int bs_put_byte(int val) {
    bs_byte_align();
    g_outbuf[g_outpos] = val & 255;
    g_outpos = g_outpos + 1;
    return 0;
}

// Exp-Golomb unsigned
int bs_put_ue(int val) {
    int tmp;
    int leadingZeros;
    int v;

    v = val + 1;

    tmp = v;
    leadingZeros = 0;
    while (tmp > 1) {
        tmp = tmp >> 1;
        leadingZeros = leadingZeros + 1;
    }

    tmp = 0;
    while (tmp < leadingZeros) {
        bs_put_bit(0);
        tmp = tmp + 1;
    }

    bs_put_bits(v, leadingZeros + 1);
    return 0;
}

// Exp-Golomb signed
int bs_put_se(int val) {
    int code;
    if (val > 0) {
        code = 2 * val - 1;
    } else {
        code = -2 * val;
    }
    bs_put_ue(code);
    return 0;
}

// ============================================================
// NAL
// ============================================================

int nal_start() {
    bs_byte_align();
    g_outbuf[g_outpos] = 0;
    g_outpos = g_outpos + 1;
    g_outbuf[g_outpos] = 0;
    g_outpos = g_outpos + 1;
    g_outbuf[g_outpos] = 0;
    g_outpos = g_outpos + 1;
    g_outbuf[g_outpos] = 1;
    g_outpos = g_outpos + 1;
    return 0;
}

int nal_header(int ref_idc, int type) {
    int byte;
    byte = ((ref_idc & 3) << 5) | (type & 31);
    bs_put_bits(byte, 8);
    return 0;
}

// ============================================================
// SPS
// ============================================================

int write_sps() {
    nal_start();
    nal_header(3, 7);

    // profile_idc = 66 (Baseline)
    bs_put_bits(66, 8);

    // constraint_set0_flag=1, constraint_set1_flag=1
    bs_put_bits(192, 8);

    // level_idc = 30
    bs_put_bits(30, 8);

    // seq_parameter_set_id = 0
    bs_put_ue(0);

    // log2_max_frame_num_minus4 = 0
    bs_put_ue(0);

    // pic_order_cnt_type = 2
    bs_put_ue(2);

    // max_num_ref_frames = 0
    bs_put_ue(0);

    // gaps_in_frame_num_value_allowed_flag = 0
    bs_put_bit(0);

    // pic_width_in_mbs_minus1
    bs_put_ue(g_mb_width - 1);

    // pic_height_in_map_units_minus1
    bs_put_ue(g_mb_height - 1);

    // frame_mbs_only_flag = 1
    bs_put_bit(1);

    // direct_8x8_inference_flag = 0
    bs_put_bit(0);

    // frame_cropping_flag = 0
    bs_put_bit(0);

    // vui_parameters_present_flag = 0
    bs_put_bit(0);

    // rbsp_trailing_bits
    bs_put_bit(1);
    bs_byte_align();

    return 0;
}

// ============================================================
// PPS
// ============================================================

int write_pps() {
    nal_start();
    nal_header(3, 8);

    // pic_parameter_set_id = 0
    bs_put_ue(0);

    // seq_parameter_set_id = 0
    bs_put_ue(0);

    // entropy_coding_mode_flag = 0 (CAVLC)
    bs_put_bit(0);

    // bottom_field_pic_order_in_frame_present_flag = 0
    bs_put_bit(0);

    // num_slice_groups_minus1 = 0
    bs_put_ue(0);

    // num_ref_idx_l0_default_active_minus1 = 0
    bs_put_ue(0);

    // num_ref_idx_l1_default_active_minus1 = 0
    bs_put_ue(0);

    // weighted_pred_flag = 0
    bs_put_bit(0);

    // weighted_bipred_idc = 0
    bs_put_bits(0, 2);

    // pic_init_qp_minus26 = 0
    bs_put_se(0);

    // pic_init_qs_minus26 = 0
    bs_put_se(0);

    // chroma_qp_index_offset = 0
    bs_put_se(0);

    // deblocking_filter_control_present_flag = 0
    bs_put_bit(0);

    // constrained_intra_pred_flag = 0
    bs_put_bit(0);

    // redundant_pic_cnt_present_flag = 0
    bs_put_bit(0);

    // rbsp_trailing_bits
    bs_put_bit(1);
    bs_byte_align();

    return 0;
}

// ============================================================
// Slice Header (IDR)
// ============================================================

int write_slice_header() {
    // first_mb_in_slice = 0
    bs_put_ue(0);

    // slice_type = 7 (I slice)
    bs_put_ue(7);

    // pic_parameter_set_id = 0
    bs_put_ue(0);

    // frame_num = 0 (4 bits)
    bs_put_bits(0, 4);

    // idr_pic_id = 0
    bs_put_ue(0);

    // no_output_of_prior_pics_flag = 0
    bs_put_bit(0);

    // long_term_reference_flag = 0
    bs_put_bit(0);

    // slice_qp_delta = 0
    bs_put_se(0);

    return 0;
}

// ============================================================
// I_PCM マクロブロック符号化
// ============================================================

int encode_mb_ipcm(int mb_x, int mb_y) {
    int x;
    int y;
    int idx;

    // mb_type = 25 (I_PCM for I slice)
    bs_put_ue(25);

    // pcm_alignment_zero_bit (byte align)
    bs_byte_align();

    // 256 samples of luma (16x16)
    y = 0;
    while (y < 16) {
        x = 0;
        while (x < 16) {
            idx = (mb_y * 16 + y) * g_width + (mb_x * 16 + x);
            bs_put_byte(g_frame_y[idx]);
            x = x + 1;
        }
        y = y + 1;
    }

    // 64 samples of Cb (8x8)
    y = 0;
    while (y < 8) {
        x = 0;
        while (x < 8) {
            idx = (mb_y * 8 + y) * (g_width / 2) + (mb_x * 8 + x);
            bs_put_byte(g_frame_u[idx]);
            x = x + 1;
        }
        y = y + 1;
    }

    // 64 samples of Cr (8x8)
    y = 0;
    while (y < 8) {
        x = 0;
        while (x < 8) {
            idx = (mb_y * 8 + y) * (g_width / 2) + (mb_x * 8 + x);
            bs_put_byte(g_frame_v[idx]);
            x = x + 1;
        }
        y = y + 1;
    }

    return 0;
}

// ============================================================
// IDRスライス符号化
// ============================================================

int write_slice_idr() {
    int mb_x;
    int mb_y;

    nal_start();
    nal_header(3, 5);

    write_slice_header();

    mb_y = 0;
    while (mb_y < g_mb_height) {
        mb_x = 0;
        while (mb_x < g_mb_width) {
            encode_mb_ipcm(mb_x, mb_y);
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
// テスト画像生成
// ============================================================

int generate_test_image() {
    int x;
    int y;
    int val;

    // Luma: グラデーション
    y = 0;
    while (y < g_height) {
        x = 0;
        while (x < g_width) {
            // 左から右へのグラデーション
            val = (x * 255) / (g_width - 1);
            g_frame_y[y * g_width + x] = val;
            x = x + 1;
        }
        y = y + 1;
    }

    // Chroma: グレー (128)
    y = 0;
    while (y < g_height / 2) {
        x = 0;
        while (x < g_width / 2) {
            g_frame_u[y * (g_width / 2) + x] = 128;
            g_frame_v[y * (g_width / 2) + x] = 128;
            x = x + 1;
        }
        y = y + 1;
    }

    return 0;
}

// ============================================================
// エンコーダー初期化
// ============================================================

int encoder_init(int width, int height) {
    g_width = width;
    g_height = height;
    g_mb_width = (width + 15) / 16;
    g_mb_height = (height + 15) / 16;
    g_qp = 26;

    bs_init();

    return 0;
}

// ============================================================
// 出力
// ============================================================

int output_binary() {
    int i;
    i = 0;
    while (i < g_outpos) {
        putchar(g_outbuf[i]);
        i = i + 1;
    }
    return 0;
}

// ============================================================
// メイン
// ============================================================

int main() {
    // 16x16 ピクセル
    encoder_init(16, 16);

    // テスト画像生成
    generate_test_image();

    // エンコード
    write_sps();
    write_pps();
    write_slice_idr();

    // 出力
    output_binary();

    return 0;
}
