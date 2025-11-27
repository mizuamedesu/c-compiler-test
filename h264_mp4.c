/*
 * H.264 Video Encoder + MP4 Container
 * 複数フレームのアニメーションをH.264でエンコードしMP4で出力
 * libcのみ使用、自作インタープリター用
 */

// ============================================================
// グローバル変数
// ============================================================

int g_width;
int g_height;
int g_fps;
int g_num_frames;

// フレームデータ (16x16)
int g_frame_y[256];
int g_frame_u[64];
int g_frame_v[64];

// H.264 NALユニットバッファ
int g_sps[32];
int g_sps_len;
int g_pps[32];
int g_pps_len;

// フレームデータ (各フレームのNALユニット)
int g_frame_data[100000];
int g_frame_sizes[100];  // 各フレームのサイズ
int g_frame_offsets[100]; // 各フレームのオフセット
int g_total_frame_data;

// MP4出力バッファ
int g_mp4_buf[200000];
int g_mp4_pos;

// ビットストリーム
int g_bitbuf;
int g_bitpos;
int g_nal_buf[10000];
int g_nal_pos;

// ============================================================
// ビットストリーム操作
// ============================================================

int bs_init() {
    g_bitbuf = 0;
    g_bitpos = 0;
    g_nal_pos = 0;
    return 0;
}

int bs_put_bit(int bit) {
    g_bitbuf = (g_bitbuf << 1) | (bit & 1);
    g_bitpos = g_bitpos + 1;
    if (g_bitpos == 8) {
        g_nal_buf[g_nal_pos] = g_bitbuf;
        g_nal_pos = g_nal_pos + 1;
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
    g_nal_buf[g_nal_pos] = val & 255;
    g_nal_pos = g_nal_pos + 1;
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
// H.264 SPS/PPS生成
// ============================================================

int h264_write_sps() {
    int i;
    bs_init();

    // NAL header: nal_ref_idc=3, nal_unit_type=7 (SPS)
    bs_put_byte(103);  // 0x67

    // profile_idc = 66 (Baseline)
    bs_put_bits(66, 8);
    // constraint_set0_flag=1, constraint_set1_flag=1, others=0
    bs_put_bits(192, 8);  // 0xC0
    // level_idc = 30
    bs_put_bits(30, 8);
    // seq_parameter_set_id = 0
    bs_put_ue(0);
    // log2_max_frame_num_minus4 = 0
    bs_put_ue(0);
    // pic_order_cnt_type = 2
    bs_put_ue(2);
    // max_num_ref_frames = 1
    bs_put_ue(1);
    // gaps_in_frame_num_allowed_flag = 0
    bs_put_bit(0);
    // pic_width_in_mbs_minus1 = 0 (1 MB = 16 pixels)
    bs_put_ue(0);
    // pic_height_in_map_units_minus1 = 0
    bs_put_ue(0);
    // frame_mbs_only_flag = 1
    bs_put_bit(1);
    // direct_8x8_inference_flag = 1
    bs_put_bit(1);
    // frame_cropping_flag = 0
    bs_put_bit(0);
    // vui_parameters_present_flag = 0
    bs_put_bit(0);

    // rbsp_trailing_bits
    bs_put_bit(1);
    bs_byte_align();

    // コピー
    g_sps_len = g_nal_pos;
    i = 0;
    while (i < g_nal_pos) {
        g_sps[i] = g_nal_buf[i];
        i = i + 1;
    }
    return 0;
}

int h264_write_pps() {
    int i;
    bs_init();

    // NAL header: nal_ref_idc=3, nal_unit_type=8 (PPS)
    bs_put_byte(104);  // 0x68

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

    // コピー
    g_pps_len = g_nal_pos;
    i = 0;
    while (i < g_nal_pos) {
        g_pps[i] = g_nal_buf[i];
        i = i + 1;
    }
    return 0;
}

// ============================================================
// H.264 IDRスライス (I_PCMモード)
// ============================================================

int h264_write_idr_slice(int frame_num) {
    int i;
    int x;
    int y;

    bs_init();

    // NAL header: nal_ref_idc=3, nal_unit_type=5 (IDR)
    bs_put_byte(101);  // 0x65

    // Slice header
    // first_mb_in_slice = 0
    bs_put_ue(0);
    // slice_type = 7 (I slice, all MBs are I)
    bs_put_ue(7);
    // pic_parameter_set_id = 0
    bs_put_ue(0);
    // frame_num (log2_max_frame_num=4, so 4 bits)
    bs_put_bits(frame_num & 15, 4);
    // idr_pic_id
    bs_put_ue(frame_num & 15);
    // no_output_of_prior_pics_flag = 0, long_term_reference_flag = 0
    bs_put_bit(0);
    bs_put_bit(0);
    // slice_qp_delta = 0
    bs_put_se(0);

    // Macroblock layer - I_PCM mode
    // mb_type = 25 (I_PCM in I slice)
    bs_put_ue(25);

    // pcm_alignment_zero_bit - byte align
    bs_byte_align();

    // pcm_sample_luma (256 bytes for 16x16)
    y = 0;
    while (y < 16) {
        x = 0;
        while (x < 16) {
            bs_put_byte(g_frame_y[y * 16 + x]);
            x = x + 1;
        }
        y = y + 1;
    }

    // pcm_sample_chroma Cb (64 bytes for 8x8)
    i = 0;
    while (i < 64) {
        bs_put_byte(g_frame_u[i]);
        i = i + 1;
    }

    // pcm_sample_chroma Cr (64 bytes for 8x8)
    i = 0;
    while (i < 64) {
        bs_put_byte(g_frame_v[i]);
        i = i + 1;
    }

    // rbsp_trailing_bits
    bs_put_bit(1);
    bs_byte_align();

    return g_nal_pos;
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
    int u_idx;
    int v_idx;

    // 中心が動く円のアニメーション
    // 中心位置を計算（円運動）
    // sin/cosの近似を使用
    // frame_idx * 2 * PI / num_frames の sin/cos

    // 簡単のため、中心が左から右に移動する
    cx = (frame_idx * 14 / (g_num_frames - 1)) + 1;  // 1-15の範囲
    cy = 8;

    // Yプレーン（輝度）
    y = 0;
    while (y < 16) {
        x = 0;
        while (x < 16) {
            dx = x - cx;
            dy = y - cy;
            dist = dx * dx + dy * dy;

            if (dist < 25) {
                // 円の中は白
                val = 235;
            } else {
                // 背景はグラデーション
                val = 16 + (x * 8);
            }

            g_frame_y[y * 16 + x] = val;
            x = x + 1;
        }
        y = y + 1;
    }

    // U/Vプレーン（色差）
    y = 0;
    while (y < 8) {
        x = 0;
        while (x < 8) {
            u_idx = y * 8 + x;
            v_idx = y * 8 + x;

            // 4x4ブロックの中心をチェック
            dx = (x * 2 + 1) - cx;
            dy = (y * 2 + 1) - cy;
            dist = dx * dx + dy * dy;

            if (dist < 30) {
                // 円の中は青っぽく
                g_frame_u[u_idx] = 200;
                g_frame_v[v_idx] = 100;
            } else {
                // 背景はニュートラル
                g_frame_u[u_idx] = 128;
                g_frame_v[v_idx] = 128;
            }
            x = x + 1;
        }
        y = y + 1;
    }

    return 0;
}

// ============================================================
// 全フレームをエンコード
// ============================================================

int encode_all_frames() {
    int f;
    int nal_len;
    int i;

    g_total_frame_data = 0;

    f = 0;
    while (f < g_num_frames) {
        // フレーム生成
        generate_frame(f);

        // オフセットを記録
        g_frame_offsets[f] = g_total_frame_data;

        // IDRスライスをエンコード
        nal_len = h264_write_idr_slice(f);

        // フレームデータをコピー
        i = 0;
        while (i < nal_len) {
            g_frame_data[g_total_frame_data] = g_nal_buf[i];
            g_total_frame_data = g_total_frame_data + 1;
            i = i + 1;
        }

        // サイズを記録
        g_frame_sizes[f] = nal_len;

        f = f + 1;
    }

    return 0;
}

// ============================================================
// MP4出力
// ============================================================

int mp4_put_byte(int val) {
    g_mp4_buf[g_mp4_pos] = val & 255;
    g_mp4_pos = g_mp4_pos + 1;
    return 0;
}

int mp4_put_be16(int val) {
    mp4_put_byte((val >> 8) & 255);
    mp4_put_byte(val & 255);
    return 0;
}

int mp4_put_be32(int val) {
    mp4_put_byte((val >> 24) & 255);
    mp4_put_byte((val >> 16) & 255);
    mp4_put_byte((val >> 8) & 255);
    mp4_put_byte(val & 255);
    return 0;
}

int mp4_put_bytes(int data[], int len) {
    int i;
    i = 0;
    while (i < len) {
        mp4_put_byte(data[i]);
        i = i + 1;
    }
    return 0;
}

// 4文字のボックスタイプを書き込む
int mp4_put_type(int c1, int c2, int c3, int c4) {
    mp4_put_byte(c1);
    mp4_put_byte(c2);
    mp4_put_byte(c3);
    mp4_put_byte(c4);
    return 0;
}

// ============================================================
// MP4ボックス作成
// ============================================================

int write_ftyp() {
    // ftyp box
    mp4_put_be32(20);  // size
    mp4_put_type(102, 116, 121, 112);  // "ftyp"
    mp4_put_type(105, 115, 111, 109);  // "isom" - major brand
    mp4_put_be32(512);  // minor version
    mp4_put_type(105, 115, 111, 109);  // "isom" - compatible brand
    return 0;
}

int calc_moov_size() {
    int size;
    int stts_size;
    int stsc_size;
    int stsz_size;
    int stco_size;
    int stsd_size;
    int stbl_size;
    int dinf_size;
    int vmhd_size;
    int minf_size;
    int hdlr_size;
    int mdhd_size;
    int mdia_size;
    int tkhd_size;
    int trak_size;
    int mvhd_size;

    // stts: 8 + 8 + 8 = 24
    stts_size = 24;
    // stsc: 8 + 8 + 12 = 28
    stsc_size = 28;
    // stsz: 8 + 12 + 4*num_frames
    stsz_size = 20 + 4 * g_num_frames;
    // stco: 8 + 8 + 4*num_frames
    stco_size = 16 + 4 * g_num_frames;
    // stsd: 8 + 8 + avcC
    // avc1: 8 + 78 + avcC
    // avcC: 8 + 11 + sps_len + pps_len
    stsd_size = 8 + 8 + 86 + 8 + 11 + g_sps_len + g_pps_len;
    // stbl
    stbl_size = 8 + stsd_size + stts_size + stsc_size + stsz_size + stco_size;
    // dinf: 8 + dref(28) = 36
    dinf_size = 36;
    // vmhd: 20
    vmhd_size = 20;
    // minf: 8 + vmhd + dinf + stbl
    minf_size = 8 + vmhd_size + dinf_size + stbl_size;
    // hdlr: 33
    hdlr_size = 33;
    // mdhd: 32
    mdhd_size = 32;
    // mdia: 8 + mdhd + hdlr + minf
    mdia_size = 8 + mdhd_size + hdlr_size + minf_size;
    // tkhd: 92
    tkhd_size = 92;
    // trak: 8 + tkhd + mdia
    trak_size = 8 + tkhd_size + mdia_size;
    // mvhd: 108
    mvhd_size = 108;
    // moov: 8 + mvhd + trak
    size = 8 + mvhd_size + trak_size;

    return size;
}

int write_mvhd() {
    int duration;
    duration = g_num_frames;  // タイムスケール = fps なので duration = num_frames

    mp4_put_be32(108);  // size
    mp4_put_type(109, 118, 104, 100);  // "mvhd"
    mp4_put_be32(0);    // version=0, flags=0
    mp4_put_be32(0);    // creation_time
    mp4_put_be32(0);    // modification_time
    mp4_put_be32(g_fps);  // timescale
    mp4_put_be32(duration);  // duration
    mp4_put_be32(65536);    // rate = 1.0 (fixed point 16.16)
    mp4_put_be16(256);      // volume = 1.0 (fixed point 8.8)
    mp4_put_be16(0);        // reserved
    mp4_put_be32(0);        // reserved
    mp4_put_be32(0);        // reserved
    // matrix (9 * 4 = 36 bytes)
    mp4_put_be32(65536);    // a = 1.0
    mp4_put_be32(0);        // b
    mp4_put_be32(0);        // u
    mp4_put_be32(0);        // c
    mp4_put_be32(65536);    // d = 1.0
    mp4_put_be32(0);        // v
    mp4_put_be32(0);        // x
    mp4_put_be32(0);        // y
    mp4_put_be32(1073741824); // w = 1.0 (fixed 2.30)
    // pre_defined (6 * 4 = 24 bytes)
    mp4_put_be32(0);
    mp4_put_be32(0);
    mp4_put_be32(0);
    mp4_put_be32(0);
    mp4_put_be32(0);
    mp4_put_be32(0);
    mp4_put_be32(2);  // next_track_id
    return 0;
}

int write_tkhd() {
    int duration;
    duration = g_num_frames;

    mp4_put_be32(92);  // size
    mp4_put_type(116, 107, 104, 100);  // "tkhd"
    mp4_put_byte(0);   // version
    mp4_put_byte(0);   // flags[0]
    mp4_put_byte(0);   // flags[1]
    mp4_put_byte(3);   // flags[2] = track_enabled | track_in_movie
    mp4_put_be32(0);   // creation_time
    mp4_put_be32(0);   // modification_time
    mp4_put_be32(1);   // track_id
    mp4_put_be32(0);   // reserved
    mp4_put_be32(duration);  // duration
    mp4_put_be32(0);   // reserved
    mp4_put_be32(0);   // reserved
    mp4_put_be16(0);   // layer
    mp4_put_be16(0);   // alternate_group
    mp4_put_be16(0);   // volume
    mp4_put_be16(0);   // reserved
    // matrix
    mp4_put_be32(65536);
    mp4_put_be32(0);
    mp4_put_be32(0);
    mp4_put_be32(0);
    mp4_put_be32(65536);
    mp4_put_be32(0);
    mp4_put_be32(0);
    mp4_put_be32(0);
    mp4_put_be32(1073741824);
    mp4_put_be32(g_width << 16);   // width (fixed 16.16)
    mp4_put_be32(g_height << 16);  // height (fixed 16.16)
    return 0;
}

int write_mdhd() {
    int duration;
    duration = g_num_frames;

    mp4_put_be32(32);  // size
    mp4_put_type(109, 100, 104, 100);  // "mdhd"
    mp4_put_be32(0);   // version=0, flags=0
    mp4_put_be32(0);   // creation_time
    mp4_put_be32(0);   // modification_time
    mp4_put_be32(g_fps);  // timescale
    mp4_put_be32(duration);  // duration
    mp4_put_be16(21956);  // language = "und" (5bit*3: u=21, n=14, d=4 -> 0x55C4)
    mp4_put_be16(0);   // pre_defined
    return 0;
}

int write_hdlr() {
    mp4_put_be32(33);  // size
    mp4_put_type(104, 100, 108, 114);  // "hdlr"
    mp4_put_be32(0);   // version=0, flags=0
    mp4_put_be32(0);   // pre_defined
    mp4_put_type(118, 105, 100, 101);  // "vide" handler_type
    mp4_put_be32(0);   // reserved
    mp4_put_be32(0);   // reserved
    mp4_put_be32(0);   // reserved
    mp4_put_byte(0);   // name (null-terminated, empty)
    return 0;
}

int write_vmhd() {
    mp4_put_be32(20);  // size
    mp4_put_type(118, 109, 104, 100);  // "vmhd"
    mp4_put_be32(1);   // version=0, flags=1
    mp4_put_be16(0);   // graphicsmode
    mp4_put_be16(0);   // opcolor[0]
    mp4_put_be16(0);   // opcolor[1]
    mp4_put_be16(0);   // opcolor[2]
    return 0;
}

int write_dinf() {
    mp4_put_be32(36);  // size
    mp4_put_type(100, 105, 110, 102);  // "dinf"

    // dref box
    mp4_put_be32(28);  // size
    mp4_put_type(100, 114, 101, 102);  // "dref"
    mp4_put_be32(0);   // version=0, flags=0
    mp4_put_be32(1);   // entry_count

    // url box (self-contained)
    mp4_put_be32(12);  // size
    mp4_put_type(117, 114, 108, 32);  // "url "
    mp4_put_be32(1);   // version=0, flags=1 (self-contained)

    return 0;
}

int write_stsd() {
    int avc1_size;
    int avcc_size;
    int stsd_size;
    int i;

    avcc_size = 8 + 11 + g_sps_len + g_pps_len;
    avc1_size = 86 + avcc_size;
    stsd_size = 8 + 8 + avc1_size;

    mp4_put_be32(stsd_size);  // size
    mp4_put_type(115, 116, 115, 100);  // "stsd"
    mp4_put_be32(0);   // version=0, flags=0
    mp4_put_be32(1);   // entry_count

    // avc1 box
    mp4_put_be32(avc1_size);  // size
    mp4_put_type(97, 118, 99, 49);  // "avc1"
    mp4_put_be32(0);   // reserved
    mp4_put_be16(0);   // reserved
    mp4_put_be16(1);   // data_reference_index
    mp4_put_be16(0);   // pre_defined
    mp4_put_be16(0);   // reserved
    mp4_put_be32(0);   // pre_defined
    mp4_put_be32(0);   // pre_defined
    mp4_put_be32(0);   // pre_defined
    mp4_put_be16(g_width);   // width
    mp4_put_be16(g_height);  // height
    mp4_put_be32(4718592);   // horizresolution = 72 dpi (fixed 16.16)
    mp4_put_be32(4718592);   // vertresolution = 72 dpi
    mp4_put_be32(0);   // reserved
    mp4_put_be16(1);   // frame_count
    // compressorname (32 bytes)
    i = 0;
    while (i < 32) {
        mp4_put_byte(0);
        i = i + 1;
    }
    mp4_put_be16(24);  // depth
    mp4_put_be16(-1);  // pre_defined = -1

    // avcC box
    mp4_put_be32(avcc_size);  // size
    mp4_put_type(97, 118, 99, 67);  // "avcC"
    mp4_put_byte(1);   // configurationVersion
    mp4_put_byte(66);  // AVCProfileIndication (Baseline)
    mp4_put_byte(192); // profile_compatibility
    mp4_put_byte(30);  // AVCLevelIndication (3.0)
    mp4_put_byte(255); // lengthSizeMinusOne = 3 (4-byte NAL length)
    mp4_put_byte(225); // numOfSequenceParameterSets = 1 (0xE1)
    mp4_put_be16(g_sps_len);  // SPS length
    mp4_put_bytes(g_sps, g_sps_len);  // SPS
    mp4_put_byte(1);   // numOfPictureParameterSets
    mp4_put_be16(g_pps_len);  // PPS length
    mp4_put_bytes(g_pps, g_pps_len);  // PPS

    return 0;
}

int write_stts() {
    mp4_put_be32(24);  // size
    mp4_put_type(115, 116, 116, 115);  // "stts"
    mp4_put_be32(0);   // version=0, flags=0
    mp4_put_be32(1);   // entry_count
    mp4_put_be32(g_num_frames);  // sample_count
    mp4_put_be32(1);   // sample_delta (1 frame = 1 time unit)
    return 0;
}

int write_stsc() {
    mp4_put_be32(28);  // size
    mp4_put_type(115, 116, 115, 99);  // "stsc"
    mp4_put_be32(0);   // version=0, flags=0
    mp4_put_be32(1);   // entry_count
    mp4_put_be32(1);   // first_chunk
    mp4_put_be32(g_num_frames);  // samples_per_chunk (全フレームを1チャンク)
    mp4_put_be32(1);   // sample_description_index
    return 0;
}

int write_stsz() {
    int size;
    int i;

    size = 20 + 4 * g_num_frames;

    mp4_put_be32(size);  // size
    mp4_put_type(115, 116, 115, 122);  // "stsz"
    mp4_put_be32(0);   // version=0, flags=0
    mp4_put_be32(0);   // sample_size = 0 (variable)
    mp4_put_be32(g_num_frames);  // sample_count

    // 各サンプルのサイズ (+4 for NAL length prefix)
    i = 0;
    while (i < g_num_frames) {
        mp4_put_be32(g_frame_sizes[i] + 4);
        i = i + 1;
    }

    return 0;
}

int write_stco(int mdat_offset) {
    int size;
    int i;
    int offset;

    size = 16 + 4 * g_num_frames;

    mp4_put_be32(size);  // size
    mp4_put_type(115, 116, 99, 111);  // "stco"
    mp4_put_be32(0);   // version=0, flags=0
    mp4_put_be32(g_num_frames);  // entry_count

    // 各サンプルのオフセット
    offset = mdat_offset + 8;  // mdat header (8 bytes)
    i = 0;
    while (i < g_num_frames) {
        mp4_put_be32(offset);
        offset = offset + g_frame_sizes[i] + 4;  // +4 for NAL length
        i = i + 1;
    }

    return 0;
}

int write_stbl(int mdat_offset) {
    int stsd_size;
    int stts_size;
    int stsc_size;
    int stsz_size;
    int stco_size;
    int stbl_size;

    stsd_size = 8 + 8 + 86 + 8 + 11 + g_sps_len + g_pps_len;
    stts_size = 24;
    stsc_size = 28;
    stsz_size = 20 + 4 * g_num_frames;
    stco_size = 16 + 4 * g_num_frames;
    stbl_size = 8 + stsd_size + stts_size + stsc_size + stsz_size + stco_size;

    mp4_put_be32(stbl_size);  // size
    mp4_put_type(115, 116, 98, 108);  // "stbl"

    write_stsd();
    write_stts();
    write_stsc();
    write_stsz();
    write_stco(mdat_offset);

    return 0;
}

int write_minf(int mdat_offset) {
    int vmhd_size;
    int dinf_size;
    int stbl_size;
    int minf_size;
    int stsd_size;
    int stsz_size;
    int stco_size;

    vmhd_size = 20;
    dinf_size = 36;
    stsd_size = 8 + 8 + 86 + 8 + 11 + g_sps_len + g_pps_len;
    stsz_size = 20 + 4 * g_num_frames;
    stco_size = 16 + 4 * g_num_frames;
    stbl_size = 8 + stsd_size + 24 + 28 + stsz_size + stco_size;
    minf_size = 8 + vmhd_size + dinf_size + stbl_size;

    mp4_put_be32(minf_size);  // size
    mp4_put_type(109, 105, 110, 102);  // "minf"

    write_vmhd();
    write_dinf();
    write_stbl(mdat_offset);

    return 0;
}

int write_mdia(int mdat_offset) {
    int mdhd_size;
    int hdlr_size;
    int minf_size;
    int mdia_size;
    int vmhd_size;
    int dinf_size;
    int stbl_size;
    int stsd_size;
    int stsz_size;
    int stco_size;

    mdhd_size = 32;
    hdlr_size = 33;
    vmhd_size = 20;
    dinf_size = 36;
    stsd_size = 8 + 8 + 86 + 8 + 11 + g_sps_len + g_pps_len;
    stsz_size = 20 + 4 * g_num_frames;
    stco_size = 16 + 4 * g_num_frames;
    stbl_size = 8 + stsd_size + 24 + 28 + stsz_size + stco_size;
    minf_size = 8 + vmhd_size + dinf_size + stbl_size;
    mdia_size = 8 + mdhd_size + hdlr_size + minf_size;

    mp4_put_be32(mdia_size);  // size
    mp4_put_type(109, 100, 105, 97);  // "mdia"

    write_mdhd();
    write_hdlr();
    write_minf(mdat_offset);

    return 0;
}

int write_trak(int mdat_offset) {
    int tkhd_size;
    int mdia_size;
    int trak_size;
    int mdhd_size;
    int hdlr_size;
    int minf_size;
    int vmhd_size;
    int dinf_size;
    int stbl_size;
    int stsd_size;
    int stsz_size;
    int stco_size;

    tkhd_size = 92;
    mdhd_size = 32;
    hdlr_size = 33;
    vmhd_size = 20;
    dinf_size = 36;
    stsd_size = 8 + 8 + 86 + 8 + 11 + g_sps_len + g_pps_len;
    stsz_size = 20 + 4 * g_num_frames;
    stco_size = 16 + 4 * g_num_frames;
    stbl_size = 8 + stsd_size + 24 + 28 + stsz_size + stco_size;
    minf_size = 8 + vmhd_size + dinf_size + stbl_size;
    mdia_size = 8 + mdhd_size + hdlr_size + minf_size;
    trak_size = 8 + tkhd_size + mdia_size;

    mp4_put_be32(trak_size);  // size
    mp4_put_type(116, 114, 97, 107);  // "trak"

    write_tkhd();
    write_mdia(mdat_offset);

    return 0;
}

int write_moov(int mdat_offset) {
    int moov_size;

    moov_size = calc_moov_size();

    mp4_put_be32(moov_size);  // size
    mp4_put_type(109, 111, 111, 118);  // "moov"

    write_mvhd();
    write_trak(mdat_offset);

    return 0;
}

int write_mdat() {
    int mdat_size;
    int i;
    int f;

    // mdat size = header(8) + sum(4 + frame_size) for each frame
    mdat_size = 8;
    f = 0;
    while (f < g_num_frames) {
        mdat_size = mdat_size + 4 + g_frame_sizes[f];
        f = f + 1;
    }

    mp4_put_be32(mdat_size);  // size
    mp4_put_type(109, 100, 97, 116);  // "mdat"

    // 各フレームのNALデータ (AVCC形式: 4バイト長 + NALデータ)
    f = 0;
    while (f < g_num_frames) {
        // NAL長 (4バイト、ビッグエンディアン)
        mp4_put_be32(g_frame_sizes[f]);

        // NALデータ
        i = 0;
        while (i < g_frame_sizes[f]) {
            mp4_put_byte(g_frame_data[g_frame_offsets[f] + i]);
            i = i + 1;
        }

        f = f + 1;
    }

    return mdat_size;
}

int calc_mdat_size() {
    int size;
    int f;

    size = 8;
    f = 0;
    while (f < g_num_frames) {
        size = size + 4 + g_frame_sizes[f];
        f = f + 1;
    }
    return size;
}

// ============================================================
// メイン
// ============================================================

int main() {
    int i;
    int ftyp_size;
    int moov_size;
    int mdat_offset;
    int mdat_size;

    // 設定
    g_width = 16;
    g_height = 16;
    g_fps = 10;
    g_num_frames = 30;

    // SPS/PPS生成
    h264_write_sps();
    h264_write_pps();

    // 全フレームをエンコード
    encode_all_frames();

    // MP4出力
    g_mp4_pos = 0;

    // サイズ計算
    ftyp_size = 20;
    moov_size = calc_moov_size();
    mdat_offset = ftyp_size + moov_size;

    // ftyp
    write_ftyp();

    // moov
    write_moov(mdat_offset);

    // mdat
    write_mdat();

    // 出力
    i = 0;
    while (i < g_mp4_pos) {
        putchar(g_mp4_buf[i]);
        i = i + 1;
    }

    return 0;
}
