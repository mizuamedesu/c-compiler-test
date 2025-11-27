/*
 * H.264 Encoder + PNG Output
 * H.264エンコード → YUV→RGB変換 → PNG出力
 * 全てlibcのみ使用
 */

// ============================================================
// グローバル変数
// ============================================================

int g_width;
int g_height;

// フレームデータ
int g_frame_y[4096];
int g_frame_u[1024];
int g_frame_v[1024];
int g_frame_r[4096];
int g_frame_g[4096];
int g_frame_b[4096];

// H.264出力
int g_h264_buf[100000];
int g_h264_pos;

// PNG出力
int g_png_buf[200000];
int g_png_pos;

// CRC32テーブル
int g_crc_table[256];

// ============================================================
// ビットストリーム (H.264用)
// ============================================================

int g_bitbuf;
int g_bitpos;

int h264_init() {
    g_bitbuf = 0;
    g_bitpos = 0;
    g_h264_pos = 0;
    return 0;
}

int h264_put_bit(int bit) {
    g_bitbuf = (g_bitbuf << 1) | (bit & 1);
    g_bitpos = g_bitpos + 1;
    if (g_bitpos == 8) {
        g_h264_buf[g_h264_pos] = g_bitbuf;
        g_h264_pos = g_h264_pos + 1;
        g_bitbuf = 0;
        g_bitpos = 0;
    }
    return 0;
}

int h264_put_bits(int val, int n) {
    int i;
    int mask;
    i = n - 1;
    while (i >= 0) {
        mask = 1 << i;
        if ((val & mask) != 0) {
            h264_put_bit(1);
        } else {
            h264_put_bit(0);
        }
        i = i - 1;
    }
    return 0;
}

int h264_byte_align() {
    while (g_bitpos != 0) {
        h264_put_bit(0);
    }
    return 0;
}

int h264_put_byte(int val) {
    h264_byte_align();
    g_h264_buf[g_h264_pos] = val & 255;
    g_h264_pos = g_h264_pos + 1;
    return 0;
}

int h264_put_ue(int val) {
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
        h264_put_bit(0);
        tmp = tmp + 1;
    }
    h264_put_bits(v, zeros + 1);
    return 0;
}

int h264_put_se(int val) {
    int code;
    if (val > 0) {
        code = 2 * val - 1;
    } else {
        code = -2 * val;
    }
    h264_put_ue(code);
    return 0;
}

int h264_nal_start() {
    h264_byte_align();
    g_h264_buf[g_h264_pos] = 0;
    g_h264_pos = g_h264_pos + 1;
    g_h264_buf[g_h264_pos] = 0;
    g_h264_pos = g_h264_pos + 1;
    g_h264_buf[g_h264_pos] = 0;
    g_h264_pos = g_h264_pos + 1;
    g_h264_buf[g_h264_pos] = 1;
    g_h264_pos = g_h264_pos + 1;
    return 0;
}

// ============================================================
// H.264 SPS/PPS/Slice
// ============================================================

int g_mb_width;
int g_mb_height;

int h264_write_sps() {
    h264_nal_start();
    h264_put_bits(103, 8);  // nal_ref_idc=3, type=7
    h264_put_bits(66, 8);   // profile_idc
    h264_put_bits(192, 8);  // constraint
    h264_put_bits(30, 8);   // level
    h264_put_ue(0);         // sps_id
    h264_put_ue(0);         // log2_max_frame_num
    h264_put_ue(2);         // poc_type
    h264_put_ue(0);         // num_ref_frames
    h264_put_bit(0);        // gaps
    h264_put_ue(g_mb_width - 1);
    h264_put_ue(g_mb_height - 1);
    h264_put_bit(1);        // frame_mbs_only
    h264_put_bit(0);        // direct_8x8
    h264_put_bit(0);        // crop
    h264_put_bit(0);        // vui
    h264_put_bit(1);        // trailing
    h264_byte_align();
    return 0;
}

int h264_write_pps() {
    h264_nal_start();
    h264_put_bits(104, 8);  // nal_ref_idc=3, type=8
    h264_put_ue(0);
    h264_put_ue(0);
    h264_put_bit(0);
    h264_put_bit(0);
    h264_put_ue(0);
    h264_put_ue(0);
    h264_put_ue(0);
    h264_put_bit(0);
    h264_put_bits(0, 2);
    h264_put_se(0);
    h264_put_se(0);
    h264_put_se(0);
    h264_put_bit(0);
    h264_put_bit(0);
    h264_put_bit(0);
    h264_put_bit(1);
    h264_byte_align();
    return 0;
}

int h264_write_slice() {
    int mb_x;
    int mb_y;
    int x;
    int y;
    int idx;

    h264_nal_start();
    h264_put_bits(101, 8);  // nal_ref_idc=3, type=5 (IDR)

    // slice header
    h264_put_ue(0);         // first_mb
    h264_put_ue(7);         // slice_type
    h264_put_ue(0);         // pps_id
    h264_put_bits(0, 4);    // frame_num
    h264_put_ue(0);         // idr_pic_id
    h264_put_bit(0);        // no_output
    h264_put_bit(0);        // long_term
    h264_put_se(0);         // qp_delta

    // encode macroblocks
    mb_y = 0;
    while (mb_y < g_mb_height) {
        mb_x = 0;
        while (mb_x < g_mb_width) {
            // I_PCM
            h264_put_ue(25);
            h264_byte_align();

            // luma
            y = 0;
            while (y < 16) {
                x = 0;
                while (x < 16) {
                    idx = (mb_y * 16 + y) * g_width + (mb_x * 16 + x);
                    h264_put_byte(g_frame_y[idx]);
                    x = x + 1;
                }
                y = y + 1;
            }

            // Cb
            y = 0;
            while (y < 8) {
                x = 0;
                while (x < 8) {
                    idx = (mb_y * 8 + y) * (g_width / 2) + (mb_x * 8 + x);
                    h264_put_byte(g_frame_u[idx]);
                    x = x + 1;
                }
                y = y + 1;
            }

            // Cr
            y = 0;
            while (y < 8) {
                x = 0;
                while (x < 8) {
                    idx = (mb_y * 8 + y) * (g_width / 2) + (mb_x * 8 + x);
                    h264_put_byte(g_frame_v[idx]);
                    x = x + 1;
                }
                y = y + 1;
            }

            mb_x = mb_x + 1;
        }
        mb_y = mb_y + 1;
    }

    h264_put_bit(1);
    h264_byte_align();
    return 0;
}

int h264_encode() {
    g_mb_width = (g_width + 15) / 16;
    g_mb_height = (g_height + 15) / 16;
    h264_init();
    h264_write_sps();
    h264_write_pps();
    h264_write_slice();
    return 0;
}

// ============================================================
// YUV to RGB変換
// ============================================================

int clamp(int v) {
    if (v < 0) {
        return 0;
    }
    if (v > 255) {
        return 255;
    }
    return v;
}

int yuv_to_rgb() {
    int x;
    int y;
    int yy;
    int u;
    int v;
    int r;
    int g;
    int b;
    int idx;
    int uv_idx;

    y = 0;
    while (y < g_height) {
        x = 0;
        while (x < g_width) {
            idx = y * g_width + x;
            uv_idx = (y / 2) * (g_width / 2) + (x / 2);

            yy = g_frame_y[idx];
            u = g_frame_u[uv_idx] - 128;
            v = g_frame_v[uv_idx] - 128;

            // YUV to RGB (BT.601)
            r = yy + ((359 * v) >> 8);
            g = yy - ((88 * u + 183 * v) >> 8);
            b = yy + ((454 * u) >> 8);

            g_frame_r[idx] = clamp(r);
            g_frame_g[idx] = clamp(g);
            g_frame_b[idx] = clamp(b);

            x = x + 1;
        }
        y = y + 1;
    }
    return 0;
}

// ============================================================
// CRC32
// ============================================================

// 符号なし1ビット右シフト (算術シフト問題を回避)
int ushr1(int val) {
    return (val >> 1) & 2147483647;  // 0x7FFFFFFF
}

// 符号なし8ビット右シフト
int ushr8(int val) {
    return (val >> 8) & 16777215;  // 0x00FFFFFF
}

int crc_init() {
    int i;
    int j;
    int c;
    int poly_hi;
    int poly_lo;

    // 0xEDB88320 を2つの部分に分ける
    // 0xEDB88320 = 0xEDB80000 + 0x8320
    // しかし、XORは直接できるので、別のアプローチを取る
    // 0xEDB88320 を符号付きで表現: -306674912

    i = 0;
    while (i < 256) {
        c = i;
        j = 0;
        while (j < 8) {
            if ((c & 1) != 0) {
                c = ushr1(c) ^ (-306674912);  // 0xEDB88320
            } else {
                c = ushr1(c);
            }
            j = j + 1;
        }
        g_crc_table[i] = c;
        i = i + 1;
    }
    return 0;
}

int crc_update(int crc, int byte) {
    int idx;
    idx = (crc ^ byte) & 255;
    return ushr8(crc) ^ g_crc_table[idx];
}

int crc_calc(int start, int len) {
    int crc;
    int i;

    crc = -1;  // 0xFFFFFFFF
    i = 0;
    while (i < len) {
        crc = crc_update(crc, g_png_buf[start + i]);
        i = i + 1;
    }
    return crc ^ (-1);
}

// ============================================================
// Adler32
// ============================================================

int adler32_calc(int data[], int len) {
    int a;
    int b;
    int i;

    a = 1;
    b = 0;
    i = 0;
    while (i < len) {
        a = (a + data[i]) % 65521;
        b = (b + a) % 65521;
        i = i + 1;
    }
    return (b << 16) | a;
}

// ============================================================
// PNG出力
// ============================================================

int png_put_byte(int b) {
    g_png_buf[g_png_pos] = b & 255;
    g_png_pos = g_png_pos + 1;
    return 0;
}

int png_put_be32(int v) {
    png_put_byte((v >> 24) & 255);
    png_put_byte((v >> 16) & 255);
    png_put_byte((v >> 8) & 255);
    png_put_byte(v & 255);
    return 0;
}

int png_write_signature() {
    png_put_byte(137);
    png_put_byte(80);
    png_put_byte(78);
    png_put_byte(71);
    png_put_byte(13);
    png_put_byte(10);
    png_put_byte(26);
    png_put_byte(10);
    return 0;
}

int png_write_ihdr() {
    int crc;
    int chunk_start;

    // Length
    png_put_be32(13);

    chunk_start = g_png_pos;

    // Type "IHDR"
    png_put_byte(73);   // I
    png_put_byte(72);   // H
    png_put_byte(68);   // D
    png_put_byte(82);   // R

    // Data
    png_put_be32(g_width);
    png_put_be32(g_height);
    png_put_byte(8);    // bit depth
    png_put_byte(2);    // color type (RGB)
    png_put_byte(0);    // compression
    png_put_byte(0);    // filter
    png_put_byte(0);    // interlace

    // CRC
    crc = crc_calc(chunk_start, 17);
    png_put_be32(crc);

    return 0;
}

int png_write_idat() {
    int row_bytes;
    int raw_size;
    int deflate_size;
    int chunk_start;
    int data_start;
    int crc;
    int adler;
    int x;
    int y;
    int idx;
    int raw_data[20000];
    int raw_pos;
    int block_size;
    int nlen;

    // 1行のバイト数 (filter byte + RGB)
    row_bytes = 1 + g_width * 3;
    raw_size = row_bytes * g_height;

    // rawデータ作成
    raw_pos = 0;
    y = 0;
    while (y < g_height) {
        // filter byte (None)
        raw_data[raw_pos] = 0;
        raw_pos = raw_pos + 1;

        x = 0;
        while (x < g_width) {
            idx = y * g_width + x;
            raw_data[raw_pos] = g_frame_r[idx];
            raw_pos = raw_pos + 1;
            raw_data[raw_pos] = g_frame_g[idx];
            raw_pos = raw_pos + 1;
            raw_data[raw_pos] = g_frame_b[idx];
            raw_pos = raw_pos + 1;
            x = x + 1;
        }
        y = y + 1;
    }

    // Adler32
    adler = adler32_calc(raw_data, raw_pos);

    // DEFLATE非圧縮ブロック
    // zlib header (2) + deflate blocks + adler32 (4)
    // deflate block: 1 byte header + 2 bytes len + 2 bytes nlen + data
    deflate_size = 2 + (1 + 2 + 2 + raw_pos) + 4;

    // Chunk length
    png_put_be32(deflate_size);

    chunk_start = g_png_pos;

    // Type "IDAT"
    png_put_byte(73);   // I
    png_put_byte(68);   // D
    png_put_byte(65);   // A
    png_put_byte(84);   // T

    // zlib header
    png_put_byte(120);  // CMF: CM=8 (deflate), CINFO=7
    png_put_byte(1);    // FLG: no dict, FCHECK=1

    // DEFLATE非圧縮ブロック (最終ブロック)
    block_size = raw_pos;
    nlen = block_size ^ 65535;

    png_put_byte(1);    // BFINAL=1, BTYPE=00 (no compression)
    png_put_byte(block_size & 255);
    png_put_byte((block_size >> 8) & 255);
    png_put_byte(nlen & 255);
    png_put_byte((nlen >> 8) & 255);

    // データ
    idx = 0;
    while (idx < raw_pos) {
        png_put_byte(raw_data[idx]);
        idx = idx + 1;
    }

    // Adler32
    png_put_be32(adler);

    // CRC
    crc = crc_calc(chunk_start, g_png_pos - chunk_start);
    png_put_be32(crc);

    return 0;
}

int png_write_iend() {
    int crc;
    int chunk_start;

    // Length
    png_put_be32(0);

    chunk_start = g_png_pos;

    // Type "IEND"
    png_put_byte(73);   // I
    png_put_byte(69);   // E
    png_put_byte(78);   // N
    png_put_byte(68);   // D

    // CRC
    crc = crc_calc(chunk_start, 4);
    png_put_be32(crc);

    return 0;
}

int png_encode() {
    g_png_pos = 0;
    crc_init();

    png_write_signature();
    png_write_ihdr();
    png_write_idat();
    png_write_iend();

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
            val = (x * 255) / (g_width - 1);
            g_frame_y[y * g_width + x] = val;
            x = x + 1;
        }
        y = y + 1;
    }

    // Chroma: グレー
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
// 出力
// ============================================================

int output_h264() {
    int i;
    i = 0;
    while (i < g_h264_pos) {
        putchar(g_h264_buf[i]);
        i = i + 1;
    }
    return 0;
}

int output_png() {
    int i;
    i = 0;
    while (i < g_png_pos) {
        putchar(g_png_buf[i]);
        i = i + 1;
    }
    return 0;
}

// ============================================================
// メイン
// ============================================================

int main() {
    // 16x16ピクセル
    g_width = 16;
    g_height = 16;

    // テスト画像生成
    generate_test_image();

    // H.264エンコード
    h264_encode();

    // YUV to RGB変換
    yuv_to_rgb();

    // PNGエンコード
    png_encode();

    // PNG出力
    output_png();

    return 0;
}
