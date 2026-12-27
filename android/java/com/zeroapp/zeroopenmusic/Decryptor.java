package com.zeroapp.zeroopenmusic;

import java.io.EOFException;
import java.io.File;
import java.io.IOException;
import java.io.OutputStream;
import java.io.RandomAccessFile;
import java.nio.charset.StandardCharsets;
import java.util.Locale;

/** 将 PlatformDecrypt.cpp 的离线解密算法完整移植到 Android 原生 Java。 */
public final class Decryptor {
    private Decryptor() {}

    public enum Kind { UNSUPPORTED, QQ, KGM, VPR, NCM, KWM, XM }

    public interface CancelCheck { boolean isCancelled(); }
    public interface Progress { void onProgress(double fraction); }

    private static final int CHUNK = 1024 * 1024;
    private static final int[] KGM_HEADER = {0x7C,0xD5,0x32,0xEB,0x86,0x02,0x7F,0x4B,0xA8,0xAF,0xA6,0x8E,0x0F,0xFF,0x99,0x14};
    private static final int[] VPR_HEADER = {0x05,0x28,0xBC,0x96,0xE9,0xE4,0x5A,0x43,0x91,0xAA,0xBD,0xD0,0x7A,0xF5,0x36,0x31};
    private static final int[] VPR_MASK_DIFF = {0x25,0xDF,0xE8,0xA6,0x75,0x1E,0x75,0x0E,0x2F,0x80,0xF3,0x2D,0xB8,0xB6,0xE3,0x11,0x00};
    private static final byte[] NCM_MAGIC = "CTENFDAM".getBytes(StandardCharsets.US_ASCII);
    private static final byte[] NCM_CORE_KEY = hex("687a4852416d736f356b496e62617857");
    private static final int[] KWM_MAGIC1 = {0x79,0x65,0x65,0x6C,0x69,0x6F,0x6E,0x2D,0x6B,0x75,0x77,0x6F,0x2D,0x74,0x6D,0x65};
    private static final int[] KWM_MAGIC2 = {0x79,0x65,0x65,0x6C,0x69,0x6F,0x6E,0x2D,0x6B,0x75,0x77,0x6F,0x00,0x00,0x00,0x00};
    private static final String KWM_PREDEFINED_KEY = "MoOtOiTvINGwd2E6n0E1i7L5t2IoOoNk";

    private static final int[] KGM_TABLE1 = {
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x01, 0x21, 0x01, 0x61, 0x01, 0x21, 0x01, 0xe1, 0x01, 0x21, 0x01, 0x61, 0x01, 0x21, 0x01,
        0xd2, 0x23, 0x02, 0x02, 0x42, 0x42, 0x02, 0x02, 0xc2, 0xc2, 0x02, 0x02, 0x42, 0x42, 0x02, 0x02,
        0xd3, 0xd3, 0x02, 0x03, 0x63, 0x43, 0x63, 0x03, 0xe3, 0xc3, 0xe3, 0x03, 0x63, 0x43, 0x63, 0x03,
        0x94, 0xb4, 0x94, 0x65, 0x04, 0x04, 0x04, 0x04, 0x84, 0x84, 0x84, 0x84, 0x04, 0x04, 0x04, 0x04,
        0x95, 0x95, 0x95, 0x95, 0x04, 0x05, 0x25, 0x05, 0xe5, 0x85, 0xa5, 0x85, 0xe5, 0x05, 0x25, 0x05,
        0xd6, 0xb6, 0x96, 0xb6, 0xd6, 0x27, 0x06, 0x06, 0xc6, 0xc6, 0x86, 0x86, 0xc6, 0xc6, 0x06, 0x06,
        0xd7, 0xd7, 0x97, 0x97, 0xd7, 0xd7, 0x06, 0x07, 0xe7, 0xc7, 0xe7, 0x87, 0xe7, 0xc7, 0xe7, 0x07,
        0x18, 0x38, 0x18, 0x78, 0x18, 0x38, 0x18, 0xe9, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08,
        0x19, 0x19, 0x19, 0x19, 0x19, 0x19, 0x19, 0x19, 0x08, 0x09, 0x29, 0x09, 0x69, 0x09, 0x29, 0x09,
        0xda, 0x3a, 0x1a, 0x3a, 0x5a, 0x3a, 0x1a, 0x3a, 0xda, 0x2b, 0x0a, 0x0a, 0x4a, 0x4a, 0x0a, 0x0a,
        0xdb, 0xdb, 0x1b, 0x1b, 0x5b, 0x5b, 0x1b, 0x1b, 0xdb, 0xdb, 0x0a, 0x0b, 0x6b, 0x4b, 0x6b, 0x0b,
        0x9c, 0xbc, 0x9c, 0x7c, 0x1c, 0x3c, 0x1c, 0x7c, 0x9c, 0xbc, 0x9c, 0x6d, 0x0c, 0x0c, 0x0c, 0x0c,
        0x9d, 0x9d, 0x9d, 0x9d, 0x1d, 0x1d, 0x1d, 0x1d, 0x9d, 0x9d, 0x9d, 0x9d, 0x0c, 0x0d, 0x2d, 0x0d,
        0xde, 0xbe, 0x9e, 0xbe, 0xde, 0x3e, 0x1e, 0x3e, 0xde, 0xbe, 0x9e, 0xbe, 0xde, 0x2f, 0x0e, 0x0e,
        0xdf, 0xdf, 0x9f, 0x9f, 0xdf, 0xdf, 0x1f, 0x1f, 0xdf, 0xdf, 0x9f, 0x9f, 0xdf, 0xdf, 0x0e, 0x0f,
        0x00, 0x20, 0x00, 0x60, 0x00, 0x20, 0x00, 0xe0, 0x00, 0x20, 0x00, 0x60, 0x00, 0x20, 0x00, 0xf1
    };
    private static final int[] KGM_TABLE2 = {
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x01, 0x23, 0x01, 0x67, 0x01, 0x23, 0x01, 0xef, 0x01, 0x23, 0x01, 0x67, 0x01, 0x23, 0x01,
        0xdf, 0x21, 0x02, 0x02, 0x46, 0x46, 0x02, 0x02, 0xce, 0xce, 0x02, 0x02, 0x46, 0x46, 0x02, 0x02,
        0xde, 0xde, 0x02, 0x03, 0x65, 0x47, 0x65, 0x03, 0xed, 0xcf, 0xed, 0x03, 0x65, 0x47, 0x65, 0x03,
        0x9d, 0xbf, 0x9d, 0x63, 0x04, 0x04, 0x04, 0x04, 0x8c, 0x8c, 0x8c, 0x8c, 0x04, 0x04, 0x04, 0x04,
        0x9c, 0x9c, 0x9c, 0x9c, 0x04, 0x05, 0x27, 0x05, 0xeb, 0x8d, 0xaf, 0x8d, 0xeb, 0x05, 0x27, 0x05,
        0xdb, 0xbd, 0x9f, 0xbd, 0xdb, 0x25, 0x06, 0x06, 0xca, 0xca, 0x8e, 0x8e, 0xca, 0xca, 0x06, 0x06,
        0xda, 0xda, 0x9e, 0x9e, 0xda, 0xda, 0x06, 0x07, 0xe9, 0xcb, 0xe9, 0x8f, 0xe9, 0xcb, 0xe9, 0x07,
        0x19, 0x3b, 0x19, 0x7f, 0x19, 0x3b, 0x19, 0xe7, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08,
        0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x08, 0x09, 0x2b, 0x09, 0x6f, 0x09, 0x2b, 0x09,
        0xd7, 0x39, 0x1b, 0x39, 0x5f, 0x39, 0x1b, 0x39, 0xd7, 0x29, 0x0a, 0x0a, 0x4e, 0x4e, 0x0a, 0x0a,
        0xd6, 0xd6, 0x1a, 0x1a, 0x5e, 0x5e, 0x1a, 0x1a, 0xd6, 0xd6, 0x0a, 0x0b, 0x6d, 0x4f, 0x6d, 0x0b,
        0x95, 0xb7, 0x95, 0x7b, 0x1d, 0x3f, 0x1d, 0x7b, 0x95, 0xb7, 0x95, 0x6b, 0x0c, 0x0c, 0x0c, 0x0c,
        0x94, 0x94, 0x94, 0x94, 0x1c, 0x1c, 0x1c, 0x1c, 0x94, 0x94, 0x94, 0x94, 0x0c, 0x0d, 0x2f, 0x0d,
        0xd3, 0xb5, 0x97, 0xb5, 0xd3, 0x3d, 0x1f, 0x3d, 0xd3, 0xb5, 0x97, 0xb5, 0xd3, 0x2d, 0x0e, 0x0e,
        0xd2, 0xd2, 0x96, 0x96, 0xd2, 0xd2, 0x1e, 0x1e, 0xd2, 0xd2, 0x96, 0x96, 0xd2, 0xd2, 0x0e, 0x0f,
        0x00, 0x22, 0x00, 0x66, 0x00, 0x22, 0x00, 0xee, 0x00, 0x22, 0x00, 0x66, 0x00, 0x22, 0x00, 0xfe
    };
    private static final int[] KGM_MASK_PRE = {
        0xb8, 0xd5, 0x3d, 0xb2, 0xe9, 0xaf, 0x78, 0x8c, 0x83, 0x33, 0x71, 0x51, 0x76, 0xa0, 0xcd, 0x37,
        0x2f, 0x3e, 0x35, 0x8d, 0xa9, 0xbe, 0x98, 0xb7, 0xe7, 0x8c, 0x22, 0xce, 0x5a, 0x61, 0xdf, 0x68,
        0x69, 0x89, 0xfe, 0xa5, 0xb6, 0xde, 0xa9, 0x77, 0xfc, 0xc8, 0xbd, 0xbd, 0xe5, 0x6d, 0x3e, 0x5a,
        0x36, 0xef, 0x69, 0x4e, 0xbe, 0xe1, 0xe9, 0x66, 0x1c, 0xf3, 0xd9, 0x02, 0xb6, 0xf2, 0x12, 0x9b,
        0x44, 0xd0, 0x6f, 0xb9, 0x35, 0x89, 0xb6, 0x46, 0x6d, 0x73, 0x82, 0x06, 0x69, 0xc1, 0xed, 0xd7,
        0x85, 0xc2, 0x30, 0xdf, 0xa2, 0x62, 0xbe, 0x79, 0x2d, 0x62, 0x62, 0x3d, 0x0d, 0x7e, 0xbe, 0x48,
        0x89, 0x23, 0x02, 0xa0, 0xe4, 0xd5, 0x75, 0x51, 0x32, 0x02, 0x53, 0xfd, 0x16, 0x3a, 0x21, 0x3b,
        0x16, 0x0f, 0xc3, 0xb2, 0xbb, 0xb3, 0xe2, 0xba, 0x3a, 0x3d, 0x13, 0xec, 0xf6, 0x01, 0x45, 0x84,
        0xa5, 0x70, 0x0f, 0x93, 0x49, 0x0c, 0x64, 0xcd, 0x31, 0xd5, 0xcc, 0x4c, 0x07, 0x01, 0x9e, 0x00,
        0x1a, 0x23, 0x90, 0xbf, 0x88, 0x1e, 0x3b, 0xab, 0xa6, 0x3e, 0xc4, 0x73, 0x47, 0x10, 0x7e, 0x3b,
        0x5e, 0xbc, 0xe3, 0x00, 0x84, 0xff, 0x09, 0xd4, 0xe0, 0x89, 0x0f, 0x5b, 0x58, 0x70, 0x4f, 0xfb,
        0x65, 0xd8, 0x5c, 0x53, 0x1b, 0xd3, 0xc8, 0xc6, 0xbf, 0xef, 0x98, 0xb0, 0x50, 0x4f, 0x0f, 0xea,
        0xe5, 0x83, 0x58, 0x8c, 0x28, 0x2c, 0x84, 0x67, 0xcd, 0xd0, 0x9e, 0x47, 0xdb, 0x27, 0x50, 0xca,
        0xf4, 0x63, 0x63, 0xe8, 0x97, 0x7f, 0x1b, 0x4b, 0x0c, 0xc2, 0xc1, 0x21, 0x4c, 0xcc, 0x58, 0xf5,
        0x94, 0x52, 0xa3, 0xf3, 0xd3, 0xe0, 0x68, 0xf4, 0x00, 0x23, 0xf3, 0x5e, 0x0a, 0x7b, 0x93, 0xdd,
        0xab, 0x12, 0xb2, 0x13, 0xe8, 0x84, 0xd7, 0xa7, 0x9f, 0x0f, 0x32, 0x4c, 0x55, 0x1d, 0x04, 0x36,
        0x52, 0xdc, 0x03, 0xf3, 0xf9, 0x4e, 0x42, 0xe9, 0x3d, 0x61, 0xef, 0x7c, 0xb6, 0xb3, 0x93, 0x50
    };
    private static final int[] AES_SBOX = {
        0x63, 0x7c, 0x77, 0x7b, 0xf2, 0x6b, 0x6f, 0xc5, 0x30, 0x01, 0x67, 0x2b, 0xfe, 0xd7, 0xab, 0x76,
        0xca, 0x82, 0xc9, 0x7d, 0xfa, 0x59, 0x47, 0xf0, 0xad, 0xd4, 0xa2, 0xaf, 0x9c, 0xa4, 0x72, 0xc0,
        0xb7, 0xfd, 0x93, 0x26, 0x36, 0x3f, 0xf7, 0xcc, 0x34, 0xa5, 0xe5, 0xf1, 0x71, 0xd8, 0x31, 0x15,
        0x04, 0xc7, 0x23, 0xc3, 0x18, 0x96, 0x05, 0x9a, 0x07, 0x12, 0x80, 0xe2, 0xeb, 0x27, 0xb2, 0x75,
        0x09, 0x83, 0x2c, 0x1a, 0x1b, 0x6e, 0x5a, 0xa0, 0x52, 0x3b, 0xd6, 0xb3, 0x29, 0xe3, 0x2f, 0x84,
        0x53, 0xd1, 0x00, 0xed, 0x20, 0xfc, 0xb1, 0x5b, 0x6a, 0xcb, 0xbe, 0x39, 0x4a, 0x4c, 0x58, 0xcf,
        0xd0, 0xef, 0xaa, 0xfb, 0x43, 0x4d, 0x33, 0x85, 0x45, 0xf9, 0x02, 0x7f, 0x50, 0x3c, 0x9f, 0xa8,
        0x51, 0xa3, 0x40, 0x8f, 0x92, 0x9d, 0x38, 0xf5, 0xbc, 0xb6, 0xda, 0x21, 0x10, 0xff, 0xf3, 0xd2,
        0xcd, 0x0c, 0x13, 0xec, 0x5f, 0x97, 0x44, 0x17, 0xc4, 0xa7, 0x7e, 0x3d, 0x64, 0x5d, 0x19, 0x73,
        0x60, 0x81, 0x4f, 0xdc, 0x22, 0x2a, 0x90, 0x88, 0x46, 0xee, 0xb8, 0x14, 0xde, 0x5e, 0x0b, 0xdb,
        0xe0, 0x32, 0x3a, 0x0a, 0x49, 0x06, 0x24, 0x5c, 0xc2, 0xd3, 0xac, 0x62, 0x91, 0x95, 0xe4, 0x79,
        0xe7, 0xc8, 0x37, 0x6d, 0x8d, 0xd5, 0x4e, 0xa9, 0x6c, 0x56, 0xf4, 0xea, 0x65, 0x7a, 0xae, 0x08,
        0xba, 0x78, 0x25, 0x2e, 0x1c, 0xa6, 0xb4, 0xc6, 0xe8, 0xdd, 0x74, 0x1f, 0x4b, 0xbd, 0x8b, 0x8a,
        0x70, 0x3e, 0xb5, 0x66, 0x48, 0x03, 0xf6, 0x0e, 0x61, 0x35, 0x57, 0xb9, 0x86, 0xc1, 0x1d, 0x9e,
        0xe1, 0xf8, 0x98, 0x11, 0x69, 0xd9, 0x8e, 0x94, 0x9b, 0x1e, 0x87, 0xe9, 0xce, 0x55, 0x28, 0xdf,
        0x8c, 0xa1, 0x89, 0x0d, 0xbf, 0xe6, 0x42, 0x68, 0x41, 0x99, 0x2d, 0x0f, 0xb0, 0x54, 0xbb, 0x16
    };

    private static int u8(byte b) { return b & 0xFF; }
    private static byte[] hex(String s) {
        byte[] out = new byte[s.length() / 2];
        for (int i = 0; i < out.length; i++) out[i] = (byte) Integer.parseInt(s.substring(i * 2, i * 2 + 2), 16);
        return out;
    }
    private static long le32(byte[] b, int off) {
        return (u8(b[off])) | ((long) u8(b[off + 1]) << 8) | ((long) u8(b[off + 2]) << 16) | ((long) u8(b[off + 3]) << 24);
    }
    private static long le64(byte[] b, int off) {
        long v = 0;
        for (int i = 0; i < 8; i++) v |= ((long) u8(b[off + i])) << (8 * i);
        return v;
    }
    private static String extOf(String name) {
        int dot = name.lastIndexOf('.');
        return dot >= 0 ? name.substring(dot + 1).toLowerCase(Locale.ROOT) : "";
    }
    public static Kind kindForName(String name) {
        switch (extOf(name)) {
            case "mflac": case "mflac0": case "mgg": case "mgg1": return Kind.QQ;
            case "kgm": case "kgma": return Kind.KGM;
            case "vpr": return Kind.VPR;
            case "ncm": return Kind.NCM;
            case "kwm": return Kind.KWM;
            case "xm": return Kind.XM;
            default: return Kind.UNSUPPORTED;
        }
    }
    public static boolean isSupportedName(String name) { return kindForName(name) != Kind.UNSUPPORTED; }
    public static String supportedSuffixes() {
        return "QQ 音乐 .mflac / .mflac0 / .mgg / .mgg1；酷狗 .kgm / .kgma / .vpr；网易云 .ncm；酷我 .kwm；喜马拉雅/虾米 .xm";
    }
    public static String displayName(Kind k) {
        switch (k) {
            case QQ: return "QQ 音乐";
            case KGM: case VPR: return "酷狗音乐";
            case NCM: return "网易云音乐";
            case KWM: return "酷我音乐";
            case XM: return "喜马拉雅/虾米";
            default: return "未知格式";
        }
    }
    private static String sniffExtension(byte[] head, int len) {
        if (len >= 4 && head[0]=='f' && head[1]=='L' && head[2]=='a' && head[3]=='C') return ".flac";
        if (len >= 4 && head[0]=='O' && head[1]=='g' && head[2]=='g' && head[3]=='S') return ".ogg";
        if (len >= 12 && head[0]=='R' && head[1]=='I' && head[2]=='F' && head[3]=='F' && head[8]=='W' && head[9]=='A' && head[10]=='V' && head[11]=='E') return ".wav";
        if (len >= 12 && head[4]=='f' && head[5]=='t' && head[6]=='y' && head[7]=='p') return ".m4a";
        if (len >= 3 && head[0]=='I' && head[1]=='D' && head[2]=='3') return ".mp3";
        if (len >= 2) {
            int b0 = u8(head[0]), b1 = u8(head[1]);
            if (b0 == 0xFF && (b1 & 0xF6) == 0xF0) return ".aac";
            if (b0 == 0xFF && (b1 & 0xE0) == 0xE0) return ".mp3";
        }
        if (len >= 4 && head[0]=='M' && head[1]=='A' && head[2]=='C' && head[3]==' ') return ".ape";
        if (len >= 4 && head[0]=='w' && head[1]=='v' && head[2]=='p' && head[3]=='k') return ".wv";
        return "";
    }
    private static int kgmMaskAt(long pos) {
        long offset = pos >> 4;
        int value = 0;
        while (offset >= 0x11) {
            value ^= KGM_TABLE1[(int)(offset % 272)];
            offset >>= 4;
            value ^= KGM_TABLE2[(int)(offset % 272)];
            offset >>= 4;
        }
        return (KGM_MASK_PRE[(int)(pos % 272)] ^ value) & 0xFF;
    }
    private static void decryptKgmChunk(byte[] data, int size, long offset, byte[] key, boolean isVpr) {
        for (int i = 0; i < size; i++) {
            long pos = offset + i;
            int med8 = u8(key[(int)(pos % 17)]) ^ u8(data[i]);
            med8 ^= ((med8 & 0x0F) << 4);
            int msk8 = kgmMaskAt(pos);
            msk8 ^= ((msk8 & 0x0F) << 4);
            int value = (med8 ^ msk8) & 0xFF;
            if (isVpr) value ^= VPR_MASK_DIFF[(int)(pos % 17)];
            data[i] = (byte) value;
        }
    }
    private static long parseKgmHeader(byte[] head, Kind kind, long fileSize, byte[] outKey) throws IOException {
        if (head.length < 0x30) throw new IOException("文件过短，不是有效的酷狗加密文件");
        int[] expected = kind == Kind.VPR ? VPR_HEADER : KGM_HEADER;
        for (int i = 0; i < 16; i++) if (u8(head[i]) != expected[i]) {
            throw new IOException(kind == Kind.VPR ? "不是有效的酷狗 VPR 加密文件（文件头不匹配）" : "不是有效的酷狗加密文件（文件头不匹配）");
        }
        long headerLen = le32(head, 0x10);
        if (headerLen < 0x30 || headerLen > 64L * 1024 * 1024 || headerLen >= fileSize) throw new IOException("文件损坏（音频数据偏移无效）");
        System.arraycopy(head, 0x1C, outKey, 0, 16);
        outKey[16] = 0;
        return headerLen;
    }
    private static String probeKgm(File f, Kind kind) throws IOException {
        try (RandomAccessFile raf = new RandomAccessFile(f, "r")) {
            long fileSize = raf.length();
            byte[] head = new byte[(int) Math.min(0x40, fileSize)];
            raf.readFully(head);
            byte[] key = new byte[17];
            long headerLen = parseKgmHeader(head, kind, fileSize, key);
            raf.seek(headerLen);
            byte[] sample = new byte[512];
            int n = raf.read(sample);
            if (n <= 0) return "";
            decryptKgmChunk(sample, n, 0, key, kind == Kind.VPR);
            return sniffExtension(sample, n);
        } catch (IOException e) { return ""; }
    }
    public static String probeExtension(File file, Kind kind) {
        try {
            switch (kind) {
                case KGM: case VPR: return probeKgm(file, kind);
                case NCM: return probeNcm(file);
                case KWM: return probeKwm(file);
                case XM: return probeXm(file);
                case QQ:
                    return extOf(file.getName()).equals("mgg") || extOf(file.getName()).equals("mgg1") ? ".ogg" : ".flac";
                default: return "";
            }
        } catch (IOException e) { return ""; }
    }
    private static String fallbackExtension(Kind kind) {
        switch (kind) {
            case KGM: case NCM: case XM: return ".mp3";
            case VPR: case KWM: return ".flac";
            default: return "";
        }
    }
    public static String extensionFor(File file, Kind kind) {
        if (kind == Kind.QQ) {
            String e = extOf(file.getName());
            return (e.equals("mgg") || e.equals("mgg1")) ? ".ogg" : ".flac";
        }
        String probed = probeExtension(file, kind);
        return probed.isEmpty() ? fallbackExtension(kind) : probed;
    }

    // ------------------------------- AES-128-ECB
    private static int aesMul(int a, int b) {
        int result = 0;
        for (int i = 0; i < 8; i++) {
            if ((b & 1) != 0) result ^= a;
            boolean high = (a & 0x80) != 0;
            a = (a << 1) & 0xFF;
            if (high) a ^= 0x1B;
            b >>= 1;
        }
        return result & 0xFF;
    }
    private static int[] aesExpandKey(byte[] key) {
        final int[] rcon = {0x00,0x01,0x02,0x04,0x08,0x10,0x20,0x40,0x80,0x1B,0x36};
        int[] w = new int[176];
        for (int i = 0; i < 16; i++) w[i] = u8(key[i]);
        for (int i = 16; i < 176; i += 4) {
            int[] t = {w[i-4], w[i-3], w[i-2], w[i-1]};
            if (i % 16 == 0) {
                int first = t[0];
                t[0] = AES_SBOX[t[1]] ^ rcon[i / 16];
                t[1] = AES_SBOX[t[2]];
                t[2] = AES_SBOX[t[3]];
                t[3] = AES_SBOX[first];
            }
            w[i] = w[i-16] ^ t[0]; w[i+1] = w[i-15] ^ t[1]; w[i+2] = w[i-14] ^ t[2]; w[i+3] = w[i-13] ^ t[3];
        }
        return w;
    }
    private static void aesDecryptBlock(byte[] in, int inOff, byte[] out, int outOff, int[] rk) {
        int[] s = new int[16];
        for (int i = 0; i < 16; i++) s[i] = u8(in[inOff + i]);
        int[] invSbox = new int[256];
        for (int i = 0; i < 256; i++) invSbox[AES_SBOX[i]] = i;
        for (int i = 0; i < 16; i++) s[i] ^= rk[160 + i];
        for (int round = 9; round >= 1; round--) {
            // invShiftRows
            for (int r = 1; r < 4; r++) {
                int[] row = {s[r], s[r+4], s[r+8], s[r+12]};
                for (int c = 0; c < 4; c++) s[r + 4*c] = row[(c - r + 4) % 4];
            }
            for (int i = 0; i < 16; i++) s[i] = invSbox[s[i]];
            for (int i = 0; i < 16; i++) s[i] ^= rk[round * 16 + i];
            for (int c = 0; c < 4; c++) {
                int a0=s[4*c], a1=s[4*c+1], a2=s[4*c+2], a3=s[4*c+3];
                s[4*c] = aesMul(a0,14) ^ aesMul(a1,11) ^ aesMul(a2,13) ^ aesMul(a3,9);
                s[4*c+1] = aesMul(a0,9) ^ aesMul(a1,14) ^ aesMul(a2,11) ^ aesMul(a3,13);
                s[4*c+2] = aesMul(a0,13) ^ aesMul(a1,9) ^ aesMul(a2,14) ^ aesMul(a3,11);
                s[4*c+3] = aesMul(a0,11) ^ aesMul(a1,13) ^ aesMul(a2,9) ^ aesMul(a3,14);
            }
        }
        // final round (invShiftRows, invSubBytes, addRoundKey(0))
        for (int r = 1; r < 4; r++) {
            int[] row = {s[r], s[r+4], s[r+8], s[r+12]};
            for (int c = 0; c < 4; c++) s[r + 4*c] = row[(c - r + 4) % 4];
        }
        for (int i = 0; i < 16; i++) { s[i] = invSbox[s[i]] ^ rk[i]; out[outOff+i] = (byte) s[i]; }
    }
    private static byte[] aesDecryptEcb(byte[] cipher, byte[] key) throws IOException {
        if (cipher.length == 0 || cipher.length % 16 != 0 || key.length != 16) throw new IOException("AES 参数错误");
        int[] rk = aesExpandKey(key);
        byte[] plain = new byte[cipher.length];
        for (int off = 0; off < cipher.length; off += 16) aesDecryptBlock(cipher, off, plain, off, rk);
        return plain;
    }
    private static byte[] stripPkcs7(byte[] data) throws IOException {
        if (data.length == 0) throw new IOException("数据为空");
        int pad = u8(data[data.length - 1]);
        if (pad < 1 || pad > 16 || pad > data.length) throw new IOException("填充无效");
        for (int i = data.length - pad; i < data.length; i++) if (u8(data[i]) != pad) throw new IOException("填充无效");
        byte[] out = new byte[data.length - pad];
        System.arraycopy(data, 0, out, 0, out.length);
        return out;
    }

    // ------------------------------- 网易云 NCM
    private static byte[] buildNcmKeyBox(byte[] keyBlock) throws IOException {
        byte[] cipher = new byte[keyBlock.length];
        for (int i = 0; i < cipher.length; i++) cipher[i] = (byte)(u8(keyBlock[i]) ^ 0x64);
        byte[] plain = stripPkcs7(aesDecryptEcb(cipher, NCM_CORE_KEY));
        if (plain.length <= 17) throw new IOException("不是有效的网易云加密文件（密钥数据损坏）");
        byte[] keyData = new byte[plain.length - 17];
        System.arraycopy(plain, 17, keyData, 0, keyData.length);
        if (keyData.length == 0) throw new IOException("不是有效的网易云加密文件（密钥为空）");
        int[] box = new int[256];
        for (int i = 0; i < 256; i++) box[i] = i;
        int j = 0;
        for (int i = 0; i < 256; i++) {
            j = (box[i] + j + u8(keyData[i % keyData.length])) & 0xFF;
            int t = box[i]; box[i] = box[j]; box[j] = t;
        }
        byte[] keyBox = new byte[256];
        for (int i = 0; i < 256; i++) {
            int idx = (i + 1) & 0xFF;
            int si = box[idx];
            int sj = box[(idx + si) & 0xFF];
            keyBox[i] = (byte) box[(si + sj) & 0xFF];
        }
        return keyBox;
    }
    private static final class NcmInfo { byte[] keyBox; long audioOffset; }
    private static NcmInfo parseNcm(RandomAccessFile raf) throws IOException {
        raf.seek(0);
        byte[] magic = new byte[10];
        if (raf.length() < 10) throw new IOException("不是有效的网易云加密文件（文件过短）");
        raf.readFully(magic);
        // 真实 NCM 文件头为 10 字节：前 8 字节 "CTENFDAM" + 2 字节保留字段，之后才是 4 字节密钥长度
        for (int i = 0; i < 8; i++) if (magic[i] != NCM_MAGIC[i]) throw new IOException("不是有效的网易云加密文件（文件头不匹配）");
        byte[] lenBuf = new byte[4]; raf.readFully(lenBuf);
        long keyLen = le32(lenBuf, 0);
        if (keyLen == 0 || keyLen > 1024 * 1024 || keyLen % 16 != 0 || raf.length() - raf.getFilePointer() < keyLen + 4) throw new IOException("不是有效的网易云加密文件（密钥长度无效）");
        byte[] keyBlock = new byte[(int) keyLen]; raf.readFully(keyBlock);
        NcmInfo info = new NcmInfo(); info.keyBox = buildNcmKeyBox(keyBlock);
        raf.readFully(lenBuf); long metaLen = le32(lenBuf, 0);
        if (metaLen > raf.length() - raf.getFilePointer()) throw new IOException("不是有效的网易云加密文件（元数据长度无效）");
        long afterMeta = raf.getFilePointer() + metaLen;
        if (raf.length() - afterMeta < 13) throw new IOException("不是有效的网易云加密文件（元数据区不完整）");
        raf.seek(afterMeta); byte[] tail13 = new byte[13]; raf.readFully(tail13);
        // 元数据之后：CRC32(4) + Gap(5) + ImageSize(4) + Image(ImageSize) + 音频
        long imageSize = le32(tail13, 9);
        long audioOffset = afterMeta + 13 + imageSize;
        if (audioOffset < afterMeta + 13 || audioOffset >= raf.length()) throw new IOException("不是有效的网易云加密文件（封面区或音频区损坏）");
        info.audioOffset = audioOffset; return info;
    }
    private static String probeNcm(File f) throws IOException {
        try (RandomAccessFile raf = new RandomAccessFile(f, "r")) {
            NcmInfo info = parseNcm(raf); raf.seek(info.audioOffset);
            byte[] sample = new byte[512]; int n = raf.read(sample); if (n <= 0) return "";
            for (int i = 0; i < n; i++) sample[i] = (byte)(u8(sample[i]) ^ u8(info.keyBox[i & 0xFF]));
            return sniffExtension(sample, n);
        } catch (IOException e) { return ""; }
    }
    private static void decryptNcm(RandomAccessFile in, OutputStream out, CancelCheck cancel, Progress prog) throws IOException {
        NcmInfo info = parseNcm(in);
        long audioSize = in.length() - info.audioOffset;
        if (audioSize <= 0) throw new IOException("文件里没有音频数据");
        in.seek(info.audioOffset);
        long total = 0; byte[] buf = new byte[CHUNK];
        while (total < audioSize) {
            if (cancel != null && cancel.isCancelled()) throw new IOException("已停止");
            int want = (int) Math.min(CHUNK, audioSize - total);
            int n = in.read(buf, 0, want);
            if (n <= 0) throw new IOException("读取源文件失败");
            for (int i = 0; i < n; i++) buf[i] = (byte)(u8(buf[i]) ^ u8(info.keyBox[(int)((total + i) & 0xFF)]));
            out.write(buf, 0, n); total += n;
            if (prog != null) prog.onProgress((double) total / (double) audioSize);
        }
    }
    // ------------------------------- 酷我 KWM
    private static byte[] buildKwmMask(byte[] head) throws IOException {
        if (head.length < 0x400) throw new IOException("不是有效的酷我加密文件（文件过短）");
        boolean magicOk = true, magic2 = true;
        for (int i = 0; i < 16; i++) { if (u8(head[i]) != KWM_MAGIC1[i]) magicOk = false; if (u8(head[i]) != KWM_MAGIC2[i]) magic2 = false; }
        if (!magicOk && !magic2) throw new IOException("不是有效的酷我加密文件（文件头不匹配）");
        long keyValue = le64(head, 0x18);
        String keyRaw = Long.toUnsignedString(keyValue);
        if (keyRaw.isEmpty()) keyRaw = "0";
        StringBuilder keyStr = new StringBuilder();
        while (keyStr.length() < 32) keyStr.append(keyRaw);
        byte[] mask = new byte[32];
        for (int i = 0; i < 32; i++) mask[i] = (byte)(keyStr.charAt(i) ^ KWM_PREDEFINED_KEY.charAt(i));
        return mask;
    }
    private static String probeKwm(File f) throws IOException {
        try (RandomAccessFile raf = new RandomAccessFile(f, "r")) {
            byte[] head = new byte[0x400]; if (raf.length() < 0x400) return "";
            raf.readFully(head); byte[] mask = buildKwmMask(head); raf.seek(0x400);
            byte[] sample = new byte[512]; int n = raf.read(sample); if (n <= 0) return "";
            for (int i = 0; i < n; i++) sample[i] = (byte)(u8(sample[i]) ^ u8(mask[i % 32]));
            return sniffExtension(sample, n);
        } catch (IOException e) { return ""; }
    }
    private static void decryptKwm(RandomAccessFile in, OutputStream out, CancelCheck cancel, Progress prog) throws IOException {
        long fileSize = in.length(); byte[] head = new byte[0x400];
        if (fileSize < 0x400) throw new IOException("不是有效的酷我加密文件（文件过短）");
        in.seek(0); in.readFully(head); byte[] mask = buildKwmMask(head);
        long audioSize = fileSize - 0x400; if (audioSize <= 0) throw new IOException("文件里没有音频数据");
        long total = 0; byte[] buf = new byte[CHUNK];
        while (total < audioSize) {
            if (cancel != null && cancel.isCancelled()) throw new IOException("已停止");
            int want = (int) Math.min(CHUNK, audioSize - total);
            int n = in.read(buf, 0, want); if (n <= 0) throw new IOException("读取源文件失败");
            for (int i = 0; i < n; i++) buf[i] = (byte)(u8(buf[i]) ^ u8(mask[(int)((total + i) % 32)]));
            out.write(buf, 0, n); total += n;
            if (prog != null) prog.onProgress((double) total / (double) audioSize);
        }
    }
    // ------------------------------- 喜马拉雅/虾米 XM
    private static String xmExtension(byte[] head, int len) {
        if (len < 0x10) return "";
        if (!(head[0]=='i'&&head[1]=='f'&&head[2]=='m'&&head[3]=='t')) return "";
        if (u8(head[8]) != 0xFE || u8(head[9]) != 0xFE || u8(head[10]) != 0xFE || u8(head[11]) != 0xFE) return "";
        String type = new String(head, 4, 4, StandardCharsets.US_ASCII);
        if (type.equals(" WAV")) return ".wav";
        if (type.equals("FLAC")) return ".flac";
        if (type.equals(" MP3")) return ".mp3";
        if (type.equals(" A4M")) return ".m4a";
        return "";
    }
    private static String probeXm(File f) throws IOException {
        try (RandomAccessFile raf = new RandomAccessFile(f, "r")) {
            byte[] head = new byte[0x10]; if (raf.length() < 0x10) return "";
            raf.readFully(head); return xmExtension(head, 0x10);
        }
    }
    private static void decryptXm(RandomAccessFile in, OutputStream out, CancelCheck cancel, Progress prog) throws IOException {
        long fileSize = in.length(); byte[] head = new byte[0x10];
        if (fileSize < 0x10) throw new IOException("不是有效的 XM 加密文件（文件头不匹配）");
        in.seek(0); in.readFully(head);
        if (xmExtension(head, 0x10).isEmpty()) throw new IOException("不是有效的 XM 加密文件（文件头不匹配）");
        long dataOffset = (long) u8(head[0x0C]) | ((long) u8(head[0x0D]) << 8) | ((long) u8(head[0x0E]) << 16);
        int key = u8(head[0x0F]); long audioSize = fileSize - 0x10;
        if (dataOffset > audioSize) throw new IOException("不是有效的 XM 加密文件（数据偏移无效）");
        long total = 0; byte[] buf = new byte[CHUNK];
        while (total < audioSize) {
            if (cancel != null && cancel.isCancelled()) throw new IOException("已停止");
            int want = (int) Math.min(CHUNK, audioSize - total);
            int n = in.read(buf, 0, want); if (n <= 0) throw new IOException("读取源文件失败");
            for (int i = 0; i < n; i++) {
                long pos = total + i;
                if (pos >= dataOffset) {
                    int c = u8(buf[i]);
                    buf[i] = (byte)(((c - key) & 0xFF) ^ 0xFF);
                }
            }
            out.write(buf, 0, n); total += n;
            if (prog != null) prog.onProgress((double) total / (double) audioSize);
        }
    }
    // ------------------------------- dispatch
    public static void decrypt(File source, Kind kind, OutputStream out, CancelCheck cancel, Progress prog) throws IOException {
        try (RandomAccessFile in = new RandomAccessFile(source, "r")) {
            switch (kind) {
                case KGM: case VPR: {
                    long fileSize = in.length();
                    if (fileSize < 0x40) throw new IOException("文件过短，不是有效的酷狗加密文件");
                    byte[] head = new byte[0x40]; in.readFully(head);
                    byte[] key = new byte[17]; long headerLen = parseKgmHeader(head, kind, fileSize, key);
                    in.seek(headerLen);
                    long dataSize = fileSize - headerLen; long total = 0; byte[] buf = new byte[CHUNK];
                    while (total < dataSize) {
                        if (cancel != null && cancel.isCancelled()) throw new IOException("已停止");
                        int want = (int) Math.min(CHUNK, dataSize - total);
                        int n = in.read(buf, 0, want); if (n <= 0) throw new IOException("读取源文件失败");
                        decryptKgmChunk(buf, n, total, key, kind == Kind.VPR);
                        out.write(buf, 0, n); total += n;
                        if (prog != null) prog.onProgress((double) total / (double) dataSize);
                    }
                    break;
                }
                case NCM: decryptNcm(in, out, cancel, prog); break;
                case KWM: decryptKwm(in, out, cancel, prog); break;
                case XM: decryptXm(in, out, cancel, prog); break;
                case QQ: throw new IOException("安卓版暂不支持 QQ 音乐加密格式（需要 Windows 版 QQ 音乐组件），请使用 Windows 版转换");
                default: throw new IOException("不支持的加密格式");
            }
            out.flush();
        }
    }
}
