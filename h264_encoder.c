/*
 * Minimal H.264 Encoder (Baseline Profile, I-frames only)
 * H.264エンコーダー最小実装
 *
 * - Baseline Profile
 * - I-frames only (Intra prediction)
 * - CAVLC entropy coding
 * - 4x4 DCT transform
 * - Input: RAW YUV420 planar
 * - Output: H.264 Annex B bitstream
 */

// ============================================================
// グローバル変数と定数
// ============================================================

int g_width;
int g_height;
int g_mb_width;
int g_mb_height;
int g_qp;

// ビットストリームバッファ
int g_bitbuf;
int g_bitpos;
int g_outbuf[1000000];
int g_outpos;

// フレームバッファ (YUV420)
int g_frame_y[4096];    // max 64x64 for demo
int g_frame_u[1024];
int g_frame_v[1024];

// 再構築フレーム
int g_recon_y[4096];
int g_recon_u[1024];
int g_recon_v[1024];

// 量子化テーブル
int g_quant_table[16];
int g_dequant_table[16];

// ZigZagスキャン順序
int g_zigzag[16];

// CAVLC用テーブル
int g_coeff_token_len[17];
int g_coeff_token_code[17];

// ============================================================
// ビットストリーム操作
// ============================================================

int bs_init() {
    g_bitbuf = 0;
    g_bitpos = 0;
    g_outpos = 0;
    return 0;
}

int bs_write_bits(int bits, int n) {
    int i;
    i = n - 1;
    while (i >= 0) {
        g_bitbuf = g_bitbuf * 2 + ((bits / (1 << i)) % 2);
        g_bitpos = g_bitpos + 1;
        if (g_bitpos == 8) {
            g_outbuf[g_outpos] = g_bitbuf;
            g_outpos = g_outpos + 1;
            g_bitbuf = 0;
            g_bitpos = 0;
        }
        i = i - 1;
    }
    return 0;
}

int bs_write_ue(int val) {
    // Exp-Golomb unsigned
    int v;
    int len;
    int i;

    v = val + 1;
    len = 0;
    while ((1 << len) <= v) {
        len = len + 1;
    }

    // Write len-1 zeros
    i = 0;
    while (i < len - 1) {
        bs_write_bits(0, 1);
        i = i + 1;
    }

    // Write v in len bits
    bs_write_bits(v, len);
    return 0;
}

int bs_write_se(int val) {
    // Exp-Golomb signed
    int mapped;
    if (val > 0) {
        mapped = 2 * val - 1;
    } else {
        mapped = -2 * val;
    }
    bs_write_ue(mapped);
    return 0;
}

int bs_flush() {
    if (g_bitpos > 0) {
        while (g_bitpos < 8) {
            g_bitbuf = g_bitbuf * 2;
            g_bitpos = g_bitpos + 1;
        }
        g_outbuf[g_outpos] = g_bitbuf;
        g_outpos = g_outpos + 1;
        g_bitbuf = 0;
        g_bitpos = 0;
    }
    return 0;
}

int bs_write_byte(int b) {
    bs_flush();
    g_outbuf[g_outpos] = b;
    g_outpos = g_outpos + 1;
    return 0;
}

// ============================================================
// NALユニット
// ============================================================

int nal_start_code() {
    bs_flush();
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

int nal_write_header(int nal_ref_idc, int nal_unit_type) {
    int header;
    header = (nal_ref_idc * 32) + nal_unit_type;
    bs_write_bits(header, 8);
    return 0;
}

// ============================================================
// SPS (Sequence Parameter Set)
// ============================================================

int write_sps() {
    nal_start_code();
    nal_write_header(3, 7);  // nal_ref_idc=3, nal_unit_type=7 (SPS)

    // profile_idc = 66 (Baseline)
    bs_write_bits(66, 8);

    // constraint_set flags (all 0)
    bs_write_bits(0, 8);

    // level_idc = 30 (Level 3.0)
    bs_write_bits(30, 8);

    // seq_parameter_set_id
    bs_write_ue(0);

    // log2_max_frame_num_minus4
    bs_write_ue(0);

    // pic_order_cnt_type
    bs_write_ue(2);

    // num_ref_frames
    bs_write_ue(0);

    // gaps_in_frame_num_value_allowed_flag
    bs_write_bits(0, 1);

    // pic_width_in_mbs_minus1
    bs_write_ue(g_mb_width - 1);

    // pic_height_in_map_units_minus1
    bs_write_ue(g_mb_height - 1);

    // frame_mbs_only_flag
    bs_write_bits(1, 1);

    // direct_8x8_inference_flag
    bs_write_bits(0, 1);

    // frame_cropping_flag
    bs_write_bits(0, 1);

    // vui_parameters_present_flag
    bs_write_bits(0, 1);

    // rbsp_trailing_bits
    bs_write_bits(1, 1);
    bs_flush();

    return 0;
}

// ============================================================
// PPS (Picture Parameter Set)
// ============================================================

int write_pps() {
    nal_start_code();
    nal_write_header(3, 8);  // nal_ref_idc=3, nal_unit_type=8 (PPS)

    // pic_parameter_set_id
    bs_write_ue(0);

    // seq_parameter_set_id
    bs_write_ue(0);

    // entropy_coding_mode_flag = 0 (CAVLC)
    bs_write_bits(0, 1);

    // pic_order_present_flag
    bs_write_bits(0, 1);

    // num_slice_groups_minus1
    bs_write_ue(0);

    // num_ref_idx_l0_active_minus1
    bs_write_ue(0);

    // num_ref_idx_l1_active_minus1
    bs_write_ue(0);

    // weighted_pred_flag
    bs_write_bits(0, 1);

    // weighted_bipred_idc
    bs_write_bits(0, 2);

    // pic_init_qp_minus26
    bs_write_se(0);

    // pic_init_qs_minus26
    bs_write_se(0);

    // chroma_qp_index_offset
    bs_write_se(0);

    // deblocking_filter_control_present_flag
    bs_write_bits(0, 1);

    // constrained_intra_pred_flag
    bs_write_bits(0, 1);

    // redundant_pic_cnt_present_flag
    bs_write_bits(0, 1);

    // rbsp_trailing_bits
    bs_write_bits(1, 1);
    bs_flush();

    return 0;
}

// ============================================================
// スライスヘッダ
// ============================================================

int write_slice_header() {
    // first_mb_in_slice
    bs_write_ue(0);

    // slice_type = 7 (I slice, all MBs I)
    bs_write_ue(7);

    // pic_parameter_set_id
    bs_write_ue(0);

    // frame_num
    bs_write_bits(0, 4);

    // idr_pic_id (for IDR slice)
    bs_write_ue(0);

    // no_output_of_prior_pics_flag
    bs_write_bits(0, 1);

    // long_term_reference_flag
    bs_write_bits(0, 1);

    // slice_qp_delta
    bs_write_se(g_qp - 26);

    return 0;
}

// ============================================================
// テーブル初期化
// ============================================================

int init_tables() {
    int i;
    int qp_div6;
    int qp_mod6;
    int scale;

    // ZigZagスキャン順序 (4x4)
    g_zigzag[0] = 0;
    g_zigzag[1] = 1;
    g_zigzag[2] = 4;
    g_zigzag[3] = 8;
    g_zigzag[4] = 5;
    g_zigzag[5] = 2;
    g_zigzag[6] = 3;
    g_zigzag[7] = 6;
    g_zigzag[8] = 9;
    g_zigzag[9] = 12;
    g_zigzag[10] = 13;
    g_zigzag[11] = 10;
    g_zigzag[12] = 7;
    g_zigzag[13] = 11;
    g_zigzag[14] = 14;
    g_zigzag[15] = 15;

    // 量子化テーブル初期化
    qp_div6 = g_qp / 6;
    qp_mod6 = g_qp % 6;

    // 簡略化した量子化スケール
    scale = 1;
    i = 0;
    while (i < qp_div6) {
        scale = scale * 2;
        i = i + 1;
    }

    i = 0;
    while (i < 16) {
        g_quant_table[i] = scale * (qp_mod6 + 10);
        g_dequant_table[i] = scale * (qp_mod6 + 10);
        i = i + 1;
    }

    // CAVLC coeff_token テーブル (簡略版: nC=0-1の場合)
    // Total coeffs = 0
    g_coeff_token_len[0] = 1;
    g_coeff_token_code[0] = 1;

    // Total coeffs = 1-16 (簡略化)
    i = 1;
    while (i <= 16) {
        g_coeff_token_len[i] = 6;
        g_coeff_token_code[i] = i;
        i = i + 1;
    }

    return 0;
}

// ============================================================
// 4x4 DCT変換
// ============================================================

int dct4x4(int blk_in[], int blk_out[]) {
    int tmp[16];
    int i;
    int j;
    int a;
    int b;
    int c;
    int d;

    // 水平1D DCT
    i = 0;
    while (i < 4) {
        a = blk_in[i * 4 + 0];
        b = blk_in[i * 4 + 1];
        c = blk_in[i * 4 + 2];
        d = blk_in[i * 4 + 3];

        tmp[i * 4 + 0] = a + b + c + d;
        tmp[i * 4 + 1] = 2 * a + b - c - 2 * d;
        tmp[i * 4 + 2] = a - b - c + d;
        tmp[i * 4 + 3] = a - 2 * b + 2 * c - d;

        i = i + 1;
    }

    // 垂直1D DCT
    j = 0;
    while (j < 4) {
        a = tmp[0 * 4 + j];
        b = tmp[1 * 4 + j];
        c = tmp[2 * 4 + j];
        d = tmp[3 * 4 + j];

        blk_out[0 * 4 + j] = a + b + c + d;
        blk_out[1 * 4 + j] = 2 * a + b - c - 2 * d;
        blk_out[2 * 4 + j] = a - b - c + d;
        blk_out[3 * 4 + j] = a - 2 * b + 2 * c - d;

        j = j + 1;
    }

    return 0;
}

// ============================================================
// 4x4 逆DCT変換
// ============================================================

int idct4x4(int blk_in[], int blk_out[]) {
    int tmp[16];
    int i;
    int j;
    int a;
    int b;
    int c;
    int d;

    // 水平1D IDCT
    i = 0;
    while (i < 4) {
        a = blk_in[i * 4 + 0];
        b = blk_in[i * 4 + 1];
        c = blk_in[i * 4 + 2];
        d = blk_in[i * 4 + 3];

        tmp[i * 4 + 0] = a + b + c + d / 2;
        tmp[i * 4 + 1] = a + b / 2 - c - d;
        tmp[i * 4 + 2] = a - b / 2 - c + d;
        tmp[i * 4 + 3] = a - b + c - d / 2;

        i = i + 1;
    }

    // 垂直1D IDCT
    j = 0;
    while (j < 4) {
        a = tmp[0 * 4 + j];
        b = tmp[1 * 4 + j];
        c = tmp[2 * 4 + j];
        d = tmp[3 * 4 + j];

        blk_out[0 * 4 + j] = (a + b + c + d / 2 + 32) / 64;
        blk_out[1 * 4 + j] = (a + b / 2 - c - d + 32) / 64;
        blk_out[2 * 4 + j] = (a - b / 2 - c + d + 32) / 64;
        blk_out[3 * 4 + j] = (a - b + c - d / 2 + 32) / 64;

        j = j + 1;
    }

    return 0;
}

// ============================================================
// 量子化
// ============================================================

int quantize(int blk_in[], int blk_out[]) {
    int i;
    int val;
    int sign;

    i = 0;
    while (i < 16) {
        val = blk_in[i];
        if (val < 0) {
            sign = -1;
            val = -val;
        } else {
            sign = 1;
        }
        blk_out[i] = sign * (val / g_quant_table[i]);
        i = i + 1;
    }
    return 0;
}

// ============================================================
// 逆量子化
// ============================================================

int dequantize(int blk_in[], int blk_out[]) {
    int i;

    i = 0;
    while (i < 16) {
        blk_out[i] = blk_in[i] * g_dequant_table[i];
        i = i + 1;
    }
    return 0;
}

// ============================================================
// イントラ予測 (DC予測のみ、簡略版)
// ============================================================

int intra_predict_dc(int mb_x, int mb_y, int blk_x, int blk_y) {
    int sum;
    int count;
    int x;
    int y;
    int dc;
    int px;
    int py;

    sum = 0;
    count = 0;

    px = mb_x * 16 + blk_x * 4;
    py = mb_y * 16 + blk_y * 4;

    // 上からの予測
    if (py > 0) {
        x = 0;
        while (x < 4) {
            sum = sum + g_recon_y[(py - 1) * g_width + px + x];
            count = count + 1;
            x = x + 1;
        }
    }

    // 左からの予測
    if (px > 0) {
        y = 0;
        while (y < 4) {
            sum = sum + g_recon_y[(py + y) * g_width + px - 1];
            count = count + 1;
            y = y + 1;
        }
    }

    if (count > 0) {
        dc = (sum + count / 2) / count;
    } else {
        dc = 128;
    }

    return dc;
}

// ============================================================
// CAVLC エントロピー符号化 (簡略版)
// ============================================================

int cavlc_encode_block(int coeffs[]) {
    int total_coeff;
    int trailing_ones;
    int i;
    int idx;
    int level;
    int run;
    int last_nonzero;
    int levels[16];
    int runs[16];
    int level_count;
    int sign;
    int abs_level;

    // 係数をスキャンして非ゼロ係数をカウント
    total_coeff = 0;
    trailing_ones = 0;
    last_nonzero = -1;

    i = 15;
    while (i >= 0) {
        idx = g_zigzag[i];
        if (coeffs[idx] != 0) {
            if (last_nonzero < 0) {
                last_nonzero = i;
            }
            total_coeff = total_coeff + 1;

            // Trailing ones カウント
            if (coeffs[idx] == 1 || coeffs[idx] == -1) {
                if (trailing_ones < 3) {
                    trailing_ones = trailing_ones + 1;
                }
            } else {
                trailing_ones = 0;
            }
        }
        i = i - 1;
    }

    // coeff_token
    if (total_coeff == 0) {
        bs_write_bits(1, 1);  // no coefficients
        return 0;
    }

    // Simplified coeff_token encoding
    bs_write_bits(0, 3);  // prefix zeros
    bs_write_bits(total_coeff, 4);
    bs_write_bits(trailing_ones, 2);

    // 係数とランを収集
    level_count = 0;
    i = last_nonzero;
    while (i >= 0) {
        idx = g_zigzag[i];
        if (coeffs[idx] != 0) {
            levels[level_count] = coeffs[idx];

            // ランを計算
            run = 0;
            i = i - 1;
            while (i >= 0 && coeffs[g_zigzag[i]] == 0) {
                run = run + 1;
                i = i - 1;
            }
            runs[level_count] = run;
            level_count = level_count + 1;
            i = i + 1;  // 次のループで正しい位置に
        }
        i = i - 1;
    }

    // Trailing ones の符号
    i = 0;
    while (i < trailing_ones && i < level_count) {
        if (levels[i] < 0) {
            bs_write_bits(1, 1);
        } else {
            bs_write_bits(0, 1);
        }
        i = i + 1;
    }

    // 残りのレベルを符号化
    i = trailing_ones;
    while (i < level_count) {
        level = levels[i];
        if (level < 0) {
            sign = 1;
            abs_level = -level;
        } else {
            sign = 0;
            abs_level = level;
        }

        // Simplified level encoding
        if (abs_level < 8) {
            bs_write_bits(1, 1);
            bs_write_bits(abs_level - 1, 3);
            bs_write_bits(sign, 1);
        } else {
            bs_write_bits(0, 4);
            bs_write_bits(abs_level, 8);
            bs_write_bits(sign, 1);
        }

        i = i + 1;
    }

    // Total zeros
    if (total_coeff < 16) {
        int total_zeros;
        total_zeros = last_nonzero + 1 - total_coeff;
        if (total_zeros < 8) {
            bs_write_bits(total_zeros, 4);
        } else {
            bs_write_bits(8, 4);
            bs_write_bits(total_zeros - 8, 4);
        }
    }

    // Run before
    i = 0;
    while (i < level_count - 1) {
        if (runs[i] < 4) {
            bs_write_bits(runs[i], 2);
        } else {
            bs_write_bits(3, 2);
            bs_write_bits(runs[i] - 3, 3);
        }
        i = i + 1;
    }

    return 0;
}

// ============================================================
// マクロブロックエンコード
// ============================================================

int encode_macroblock(int mb_x, int mb_y) {
    int blk_x;
    int blk_y;
    int px;
    int py;
    int i;
    int j;
    int block[16];
    int dct_block[16];
    int quant_block[16];
    int dequant_block[16];
    int recon_block[16];
    int pred_dc;

    // mb_type = 0 (I_4x4)
    bs_write_ue(0);

    // intra4x4_pred_mode (DC for all, mode 2)
    // 予測モードの符号化
    blk_y = 0;
    while (blk_y < 4) {
        blk_x = 0;
        while (blk_x < 4) {
            // prev_intra4x4_pred_mode_flag = 1 (use predicted mode)
            bs_write_bits(1, 1);
            blk_x = blk_x + 1;
        }
        blk_y = blk_y + 1;
    }

    // 各4x4ブロックをエンコード
    blk_y = 0;
    while (blk_y < 4) {
        blk_x = 0;
        while (blk_x < 4) {
            px = mb_x * 16 + blk_x * 4;
            py = mb_y * 16 + blk_y * 4;

            // DC予測値を取得
            pred_dc = intra_predict_dc(mb_x, mb_y, blk_x, blk_y);

            // 予測残差を計算
            i = 0;
            while (i < 4) {
                j = 0;
                while (j < 4) {
                    block[i * 4 + j] = g_frame_y[(py + i) * g_width + px + j] - pred_dc;
                    j = j + 1;
                }
                i = i + 1;
            }

            // DCT変換
            dct4x4(block, dct_block);

            // 量子化
            quantize(dct_block, quant_block);

            // CAVLC符号化
            cavlc_encode_block(quant_block);

            // 再構築 (逆量子化 + 逆DCT + 予測)
            dequantize(quant_block, dequant_block);
            idct4x4(dequant_block, recon_block);

            i = 0;
            while (i < 4) {
                j = 0;
                while (j < 4) {
                    int val;
                    val = recon_block[i * 4 + j] + pred_dc;
                    if (val < 0) {
                        val = 0;
                    }
                    if (val > 255) {
                        val = 255;
                    }
                    g_recon_y[(py + i) * g_width + px + j] = val;
                    j = j + 1;
                }
                i = i + 1;
            }

            blk_x = blk_x + 1;
        }
        blk_y = blk_y + 1;
    }

    // Chroma (簡略化: 全て128として符号化)
    // chroma_pred_mode = 0 (DC)
    bs_write_ue(0);

    // Cb blocks (all zeros)
    i = 0;
    while (i < 4) {
        bs_write_bits(1, 1);  // no coefficients
        i = i + 1;
    }

    // Cr blocks (all zeros)
    i = 0;
    while (i < 4) {
        bs_write_bits(1, 1);  // no coefficients
        i = i + 1;
    }

    return 0;
}

// ============================================================
// フレームエンコード
// ============================================================

int encode_frame() {
    int mb_x;
    int mb_y;

    // IDRスライスを開始
    nal_start_code();
    nal_write_header(3, 5);  // nal_ref_idc=3, nal_unit_type=5 (IDR)

    write_slice_header();

    // 各マクロブロックをエンコード
    mb_y = 0;
    while (mb_y < g_mb_height) {
        mb_x = 0;
        while (mb_x < g_mb_width) {
            encode_macroblock(mb_x, mb_y);
            mb_x = mb_x + 1;
        }
        mb_y = mb_y + 1;
    }

    // rbsp_trailing_bits
    bs_write_bits(1, 1);
    bs_flush();

    return 0;
}

// ============================================================
// エンコーダー初期化
// ============================================================

int encoder_init(int width, int height, int qp) {
    int i;

    g_width = width;
    g_height = height;
    g_mb_width = (width + 15) / 16;
    g_mb_height = (height + 15) / 16;
    g_qp = qp;

    // 再構築フレームを128で初期化
    i = 0;
    while (i < 4096) {
        g_recon_y[i] = 128;
        i = i + 1;
    }
    i = 0;
    while (i < 1024) {
        g_recon_u[i] = 128;
        g_recon_v[i] = 128;
        i = i + 1;
    }

    init_tables();
    bs_init();

    return 0;
}

// ============================================================
// テストパターン生成
// ============================================================

int generate_test_pattern() {
    int x;
    int y;
    int val;

    y = 0;
    while (y < g_height) {
        x = 0;
        while (x < g_width) {
            // グラデーションパターン
            val = (x * 255) / g_width;

            // チェッカーボード追加
            if (((x / 4) + (y / 4)) % 2 == 0) {
                val = val + 50;
            }

            if (val > 255) {
                val = 255;
            }

            g_frame_y[y * g_width + x] = val;
            x = x + 1;
        }
        y = y + 1;
    }

    // Chroma (グレースケールなので128)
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
// 出力バッファ表示
// ============================================================

int print_output() {
    int i;

    print(999);  // マーカー
    print(g_outpos);  // 出力サイズ

    i = 0;
    while (i < g_outpos) {
        print(g_outbuf[i]);
        i = i + 1;
    }

    return 0;
}

// ============================================================
// メイン関数
// ============================================================

int main() {
    // 16x16のテスト画像をエンコード
    encoder_init(16, 16, 26);

    // テストパターン生成
    generate_test_pattern();

    // SPS/PPS出力
    write_sps();
    write_pps();

    // フレームエンコード
    encode_frame();

    // 結果出力
    print_output();

    return 0;
}
