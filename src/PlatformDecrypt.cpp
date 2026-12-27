#include "PlatformDecrypt.h"

#include <QByteArray>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStringList>
#include <QtEndian>

#include <cstdint>
#include <cstring>

namespace PlatformDecrypt {
namespace {

constexpr qint64 kChunkSize = 1024 * 1024;

// ------------------------------------------------------------------ 音频头识别

QString sniffExtension(const QByteArray &head)
{
    if (head.startsWith(QByteArrayLiteral("fLaC"))) {
        return QStringLiteral(".flac");
    }
    if (head.startsWith(QByteArrayLiteral("OggS"))) {
        return QStringLiteral(".ogg");
    }
    if (head.size() >= 12 && head.startsWith(QByteArrayLiteral("RIFF"))
        && head.mid(8, 4) == QByteArrayLiteral("WAVE")) {
        return QStringLiteral(".wav");
    }
    if (head.size() >= 12 && head.mid(4, 4) == QByteArrayLiteral("ftyp")) {
        return QStringLiteral(".m4a");
    }
    if (head.startsWith(QByteArrayLiteral("ID3"))) {
        return QStringLiteral(".mp3");
    }
    if (head.size() >= 2) {
        const auto b0 = static_cast<quint8>(head.at(0));
        const auto b1 = static_cast<quint8>(head.at(1));
        if (b0 == 0xFF && (b1 & 0xF6) == 0xF0) {
            return QStringLiteral(".aac");
        }
        if (b0 == 0xFF && (b1 & 0xE0) == 0xE0) {
            return QStringLiteral(".mp3");
        }
    }
    if (head.startsWith(QByteArrayLiteral("MAC "))) {
        return QStringLiteral(".ape");
    }
    if (head.startsWith(QByteArrayLiteral("wvpk"))) {
        return QStringLiteral(".wv");
    }
    return {};
}

// ------------------------------------------------------------------ 酷狗 KGM / VPR

const quint8 kKgmHeader[16] = {0x7C, 0xD5, 0x32, 0xEB, 0x86, 0x02, 0x7F, 0x4B,
                               0xA8, 0xAF, 0xA6, 0x8E, 0x0F, 0xFF, 0x99, 0x14};
const quint8 kVprHeader[16] = {0x05, 0x28, 0xBC, 0x96, 0xE9, 0xE4, 0x5A, 0x43,
                               0x91, 0xAA, 0xBD, 0xD0, 0x7A, 0xF5, 0x36, 0x31};
const quint8 kVprMaskDiff[17] = {0x25, 0xDF, 0xE8, 0xA6, 0x75, 0x1E, 0x75, 0x0E,
                                 0x2F, 0x80, 0xF3, 0x2D, 0xB8, 0xB6, 0xE3, 0x11, 0x00};

const quint8 kKgmTable1[272] = {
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
    0x00, 0x20, 0x00, 0x60, 0x00, 0x20, 0x00, 0xe0, 0x00, 0x20, 0x00, 0x60, 0x00, 0x20, 0x00, 0xf1};

const quint8 kKgmTable2[272] = {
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
    0x00, 0x22, 0x00, 0x66, 0x00, 0x22, 0x00, 0xee, 0x00, 0x22, 0x00, 0x66, 0x00, 0x22, 0x00, 0xfe};

const quint8 kKgmMaskPre[272] = {
    0xB8, 0xD5, 0x3D, 0xB2, 0xE9, 0xAF, 0x78, 0x8C, 0x83, 0x33, 0x71, 0x51, 0x76, 0xA0, 0xCD, 0x37,
    0x2F, 0x3E, 0x35, 0x8D, 0xA9, 0xBE, 0x98, 0xB7, 0xE7, 0x8C, 0x22, 0xCE, 0x5A, 0x61, 0xDF, 0x68,
    0x69, 0x89, 0xFE, 0xA5, 0xB6, 0xDE, 0xA9, 0x77, 0xFC, 0xC8, 0xBD, 0xBD, 0xE5, 0x6D, 0x3E, 0x5A,
    0x36, 0xEF, 0x69, 0x4E, 0xBE, 0xE1, 0xE9, 0x66, 0x1C, 0xF3, 0xD9, 0x02, 0xB6, 0xF2, 0x12, 0x9B,
    0x44, 0xD0, 0x6F, 0xB9, 0x35, 0x89, 0xB6, 0x46, 0x6D, 0x73, 0x82, 0x06, 0x69, 0xC1, 0xED, 0xD7,
    0x85, 0xC2, 0x30, 0xDF, 0xA2, 0x62, 0xBE, 0x79, 0x2D, 0x62, 0x62, 0x3D, 0x0D, 0x7E, 0xBE, 0x48,
    0x89, 0x23, 0x02, 0xA0, 0xE4, 0xD5, 0x75, 0x51, 0x32, 0x02, 0x53, 0xFD, 0x16, 0x3A, 0x21, 0x3B,
    0x16, 0x0F, 0xC3, 0xB2, 0xBB, 0xB3, 0xE2, 0xBA, 0x3A, 0x3D, 0x13, 0xEC, 0xF6, 0x01, 0x45, 0x84,
    0xA5, 0x70, 0x0F, 0x93, 0x49, 0x0C, 0x64, 0xCD, 0x31, 0xD5, 0xCC, 0x4C, 0x07, 0x01, 0x9E, 0x00,
    0x1A, 0x23, 0x90, 0xBF, 0x88, 0x1E, 0x3B, 0xAB, 0xA6, 0x3E, 0xC4, 0x73, 0x47, 0x10, 0x7E, 0x3B,
    0x5E, 0xBC, 0xE3, 0x00, 0x84, 0xFF, 0x09, 0xD4, 0xE0, 0x89, 0x0F, 0x5B, 0x58, 0x70, 0x4F, 0xFB,
    0x65, 0xD8, 0x5C, 0x53, 0x1B, 0xD3, 0xC8, 0xC6, 0xBF, 0xEF, 0x98, 0xB0, 0x50, 0x4F, 0x0F, 0xEA,
    0xE5, 0x83, 0x58, 0x8C, 0x28, 0x2C, 0x84, 0x67, 0xCD, 0xD0, 0x9E, 0x47, 0xDB, 0x27, 0x50, 0xCA,
    0xF4, 0x63, 0x63, 0xE8, 0x97, 0x7F, 0x1B, 0x4B, 0x0C, 0xC2, 0xC1, 0x21, 0x4C, 0xCC, 0x58, 0xF5,
    0x94, 0x52, 0xA3, 0xF3, 0xD3, 0xE0, 0x68, 0xF4, 0x00, 0x23, 0xF3, 0x5E, 0x0A, 0x7B, 0x93, 0xDD,
    0xAB, 0x12, 0xB2, 0x13, 0xE8, 0x84, 0xD7, 0xA7, 0x9F, 0x0F, 0x32, 0x4C, 0x55, 0x1D, 0x04, 0x36,
    0x52, 0xDC, 0x03, 0xF3, 0xF9, 0x4E, 0x42, 0xE9, 0x3D, 0x61, 0xEF, 0x7C, 0xB6, 0xB3, 0x93, 0x50};

quint8 kgmMaskAt(size_t pos)
{
    size_t offset = pos >> 4;
    quint8 value = 0;
    while (offset >= 0x11) {
        value ^= kKgmTable1[offset % 272];
        offset >>= 4;
        value ^= kKgmTable2[offset % 272];
        offset >>= 4;
    }
    return static_cast<quint8>(kKgmMaskPre[pos % 272] ^ value);
}

void decryptKgmChunk(quint8 *data, qint64 size, qint64 offset, const quint8 key[17], bool isVpr)
{
    for (qint64 i = 0; i < size; ++i) {
        const size_t pos = static_cast<size_t>(offset + i);
        quint8 med8 = static_cast<quint8>(key[pos % 17] ^ data[i]);
        med8 ^= static_cast<quint8>((med8 & 0x0F) << 4);
        quint8 msk8 = kgmMaskAt(pos);
        msk8 ^= static_cast<quint8>((msk8 & 0x0F) << 4);
        quint8 value = static_cast<quint8>(med8 ^ msk8);
        if (isVpr) {
            value ^= kVprMaskDiff[pos % 17];
        }
        data[i] = value;
    }
}

struct KgmHeaderInfo {
    quint32 headerLen = 0;
    quint8 key[17] = {0};
};

bool parseKgmHeader(const QByteArray &head, Kind kind, qint64 fileSize, KgmHeaderInfo *out,
                    QString *error)
{
    if (head.size() < 0x30) {
        if (error != nullptr) {
            *error = QStringLiteral("文件过短，不是有效的酷狗加密文件");
        }
        return false;
    }
    const quint8 *expected = kind == Kind::Vpr ? kVprHeader : kKgmHeader;
    if (std::memcmp(head.constData(), expected, 16) != 0) {
        if (error != nullptr) {
            *error = kind == Kind::Vpr ? QStringLiteral("不是有效的酷狗 VPR 加密文件（文件头不匹配）")
                                       : QStringLiteral("不是有效的酷狗加密文件（文件头不匹配）");
        }
        return false;
    }
    const quint32 headerLen = qFromLittleEndian<quint32>(head.constData() + 0x10);
    if (headerLen < 0x30 || headerLen > 64 * 1024 * 1024
        || static_cast<qint64>(headerLen) >= fileSize) {
        if (error != nullptr) {
            *error = QStringLiteral("文件损坏（音频数据偏移无效）");
        }
        return false;
    }
    out->headerLen = headerLen;
    std::memcpy(out->key, head.constData() + 0x1C, 16);
    out->key[16] = 0;
    return true;
}

QString probeKgm(const QString &path, Kind kind)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    const qint64 fileSize = file.size();
    const QByteArray head = file.read(0x40);
    KgmHeaderInfo info;
    if (!parseKgmHeader(head, kind, fileSize, &info, nullptr)) {
        return {};
    }
    if (!file.seek(info.headerLen)) {
        return {};
    }
    QByteArray sample = file.read(512);
    if (sample.isEmpty()) {
        return {};
    }
    decryptKgmChunk(reinterpret_cast<quint8 *>(sample.data()), sample.size(), 0, info.key,
                    kind == Kind::Vpr);
    return sniffExtension(sample);
}

bool decryptKgm(const QString &sourcePath, const QString &targetPath, Kind kind,
                const std::atomic_bool &cancelled, qint64 *bytesWritten, QString *error)
{
    QFile in(sourcePath);
    if (!in.open(QIODevice::ReadOnly)) {
        if (error != nullptr) {
            *error = QStringLiteral("无法读取源文件");
        }
        return false;
    }
    const qint64 fileSize = in.size();
    const QByteArray head = in.read(0x40);
    KgmHeaderInfo info;
    if (!parseKgmHeader(head, kind, fileSize, &info, error)) {
        return false;
    }
    if (!in.seek(info.headerLen)) {
        if (error != nullptr) {
            *error = QStringLiteral("无法定位音频数据");
        }
        return false;
    }

    QSaveFile out(targetPath);
    if (!out.open(QIODevice::WriteOnly)) {
        if (error != nullptr) {
            *error = QStringLiteral("无法创建输出文件：%1").arg(out.errorString());
        }
        return false;
    }

    const bool isVpr = kind == Kind::Vpr;
    qint64 total = 0;
    const qint64 dataSize = fileSize - static_cast<qint64>(info.headerLen);
    while (total < dataSize) {
        if (cancelled.load()) {
            out.cancelWriting();
            if (error != nullptr) {
                *error = QStringLiteral("已停止");
            }
            return false;
        }
        QByteArray chunk = in.read(qMin(kChunkSize, dataSize - total));
        if (chunk.isEmpty()) {
            out.cancelWriting();
            if (error != nullptr) {
                *error = QStringLiteral("读取源文件失败");
            }
            return false;
        }
        decryptKgmChunk(reinterpret_cast<quint8 *>(chunk.data()), chunk.size(), total, info.key,
                        isVpr);
        if (out.write(chunk) != chunk.size()) {
            out.cancelWriting();
            if (error != nullptr) {
                *error = QStringLiteral("写入输出文件失败");
            }
            return false;
        }
        total += chunk.size();
    }

    if (!out.commit()) {
        if (error != nullptr) {
            *error = QStringLiteral("保存输出文件失败：%1").arg(out.errorString());
        }
        return false;
    }
    if (bytesWritten != nullptr) {
        *bytesWritten = total;
    }
    return true;
}

// ------------------------------------------------------------------ AES-128-ECB（NCM 用）

const quint8 kAesSbox[256] = {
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
    0x8c, 0xa1, 0x89, 0x0d, 0xbf, 0xe6, 0x42, 0x68, 0x41, 0x99, 0x2d, 0x0f, 0xb0, 0x54, 0xbb, 0x16};

struct AesTables {
    quint8 invSbox[256] = {0};
    AesTables()
    {
        for (int i = 0; i < 256; ++i) {
            invSbox[kAesSbox[i]] = static_cast<quint8>(i);
        }
    }
};

const AesTables &aesTables()
{
    static const AesTables tables;
    return tables;
}

quint8 aesMul(quint8 a, quint8 b)
{
    quint8 result = 0;
    for (int i = 0; i < 8; ++i) {
        if (b & 1) {
            result ^= a;
        }
        const bool high = (a & 0x80) != 0;
        a = static_cast<quint8>(a << 1);
        if (high) {
            a ^= 0x1B;
        }
        b >>= 1;
    }
    return result;
}

void aesExpandKey(const quint8 key[16], quint8 roundKeys[176])
{
    static const quint8 rcon[11] = {0x00, 0x01, 0x02, 0x04, 0x08,
                                    0x10, 0x20, 0x40, 0x80, 0x1B, 0x36};
    quint8 w[176] = {0};
    std::memcpy(w, key, 16);
    for (int i = 16; i < 176; i += 4) {
        quint8 t[4] = {w[i - 4], w[i - 3], w[i - 2], w[i - 1]};
        if (i % 16 == 0) {
            const quint8 first = t[0];
            t[0] = static_cast<quint8>(kAesSbox[t[1]] ^ rcon[i / 16]);
            t[1] = kAesSbox[t[2]];
            t[2] = kAesSbox[t[3]];
            t[3] = kAesSbox[first];
        }
        w[i + 0] = static_cast<quint8>(w[i - 16] ^ t[0]);
        w[i + 1] = static_cast<quint8>(w[i - 15] ^ t[1]);
        w[i + 2] = static_cast<quint8>(w[i - 14] ^ t[2]);
        w[i + 3] = static_cast<quint8>(w[i - 13] ^ t[3]);
    }
    std::memcpy(roundKeys, w, 176);
}

void aesDecryptBlock(const quint8 in[16], quint8 out[16], const quint8 roundKeys[176])
{
    quint8 s[16];
    std::memcpy(s, in, 16);

    auto addRoundKey = [&](int round) {
        const quint8 *rk = roundKeys + round * 16;
        for (int i = 0; i < 16; ++i) {
            s[i] ^= rk[i];
        }
    };
    auto invShiftRows = [&]() {
        quint8 row[4];
        for (int r = 1; r < 4; ++r) {
            for (int c = 0; c < 4; ++c) {
                row[c] = s[r + 4 * c];
            }
            for (int c = 0; c < 4; ++c) {
                s[r + 4 * c] = row[(c - r + 4) % 4];
            }
        }
    };
    auto invSubBytes = [&]() {
        const AesTables &tables = aesTables();
        for (int i = 0; i < 16; ++i) {
            s[i] = tables.invSbox[s[i]];
        }
    };
    auto invMixColumns = [&]() {
        for (int c = 0; c < 4; ++c) {
            const quint8 a0 = s[4 * c + 0];
            const quint8 a1 = s[4 * c + 1];
            const quint8 a2 = s[4 * c + 2];
            const quint8 a3 = s[4 * c + 3];
            s[4 * c + 0] = static_cast<quint8>(aesMul(a0, 14) ^ aesMul(a1, 11)
                                               ^ aesMul(a2, 13) ^ aesMul(a3, 9));
            s[4 * c + 1] = static_cast<quint8>(aesMul(a0, 9) ^ aesMul(a1, 14)
                                               ^ aesMul(a2, 11) ^ aesMul(a3, 13));
            s[4 * c + 2] = static_cast<quint8>(aesMul(a0, 13) ^ aesMul(a1, 9)
                                               ^ aesMul(a2, 14) ^ aesMul(a3, 11));
            s[4 * c + 3] = static_cast<quint8>(aesMul(a0, 11) ^ aesMul(a1, 13)
                                               ^ aesMul(a2, 9) ^ aesMul(a3, 14));
        }
    };

    addRoundKey(10);
    for (int round = 9; round >= 1; --round) {
        invShiftRows();
        invSubBytes();
        addRoundKey(round);
        invMixColumns();
    }
    invShiftRows();
    invSubBytes();
    addRoundKey(0);
    std::memcpy(out, s, 16);
}

bool aesDecryptEcb(const QByteArray &cipher, const QByteArray &key, QByteArray *plain)
{
    if (cipher.isEmpty() || cipher.size() % 16 != 0 || key.size() != 16) {
        return false;
    }
    quint8 roundKeys[176];
    aesExpandKey(reinterpret_cast<const quint8 *>(key.constData()), roundKeys);
    plain->resize(cipher.size());
    for (int offset = 0; offset < cipher.size(); offset += 16) {
        aesDecryptBlock(reinterpret_cast<const quint8 *>(cipher.constData() + offset),
                        reinterpret_cast<quint8 *>(plain->data() + offset), roundKeys);
    }
    return true;
}

bool stripPkcs7(QByteArray *data)
{
    if (data->isEmpty()) {
        return false;
    }
    const quint8 pad = static_cast<quint8>(data->at(data->size() - 1));
    if (pad < 1 || pad > 16 || pad > data->size()) {
        return false;
    }
    for (int i = data->size() - pad; i < data->size(); ++i) {
        if (static_cast<quint8>(data->at(i)) != pad) {
            return false;
        }
    }
    data->chop(pad);
    return true;
}

// ------------------------------------------------------------------ 网易云 NCM

const QByteArray kNcmMagic = QByteArrayLiteral("CTENFDAM");
const QByteArray kNcmCoreKey = QByteArray::fromHex("687a4852416d736f356b496e62617857");

struct NcmInfo {
    QByteArray keyBox;
    qint64 audioOffset = 0;
};

bool buildNcmKeyBox(const QByteArray &keyBlock, QByteArray *keyBox, QString *error)
{
    QByteArray cipher = keyBlock;
    for (int i = 0; i < cipher.size(); ++i) {
        cipher[i] = static_cast<char>(static_cast<quint8>(cipher.at(i)) ^ 0x64);
    }
    QByteArray plain;
    if (!aesDecryptEcb(cipher, kNcmCoreKey, &plain) || !stripPkcs7(&plain) || plain.size() <= 17) {
        if (error != nullptr) {
            *error = QStringLiteral("不是有效的网易云加密文件（密钥数据损坏）");
        }
        return false;
    }
    const QByteArray keyData = plain.mid(17);
    if (keyData.isEmpty()) {
        if (error != nullptr) {
            *error = QStringLiteral("不是有效的网易云加密文件（密钥为空）");
        }
        return false;
    }

    int box[256];
    for (int i = 0; i < 256; ++i) {
        box[i] = i;
    }
    int j = 0;
    for (int i = 0; i < 256; ++i) {
        j = (box[i] + j + static_cast<quint8>(keyData.at(i % keyData.size()))) & 0xFF;
        std::swap(box[i], box[j]);
    }
    keyBox->resize(256);
    for (int i = 0; i < 256; ++i) {
        const int idx = (i + 1) & 0xFF;
        const int si = box[idx];
        const int sj = box[(idx + si) & 0xFF];
        (*keyBox)[i] = static_cast<char>(box[(si + sj) & 0xFF]);
    }
    return true;
}

bool parseNcm(QFile &in, NcmInfo *info, QString *error)
{
    if (!in.seek(0)) {
        return false;
    }
    const QByteArray magic = in.read(10);
    if (magic.size() != 10 || !magic.startsWith(kNcmMagic)) {
        if (error != nullptr) {
            *error = QStringLiteral("不是有效的网易云加密文件（文件头不匹配）");
        }
        return false;
    }
    const QByteArray keyLenBytes = in.read(4);
    if (keyLenBytes.size() != 4) {
        if (error != nullptr) {
            *error = QStringLiteral("不是有效的网易云加密文件（文件过短）");
        }
        return false;
    }
    const quint32 keyLen = qFromLittleEndian<quint32>(keyLenBytes.constData());
    if (keyLen == 0 || keyLen > 1024 * 1024 || keyLen % 16 != 0
        || in.size() - in.pos() < static_cast<qint64>(keyLen) + 4) {
        if (error != nullptr) {
            *error = QStringLiteral("不是有效的网易云加密文件（密钥长度无效）");
        }
        return false;
    }
    const QByteArray keyBlock = in.read(keyLen);
    if (keyBlock.size() != static_cast<int>(keyLen)) {
        if (error != nullptr) {
            *error = QStringLiteral("读取网易云密钥数据失败");
        }
        return false;
    }
    NcmInfo parsed;
    if (!buildNcmKeyBox(keyBlock, &parsed.keyBox, error)) {
        return false;
    }
    const QByteArray metaLenBytes = in.read(4);
    if (metaLenBytes.size() != 4) {
        if (error != nullptr) {
            *error = QStringLiteral("不是有效的网易云加密文件（元数据长度缺失）");
        }
        return false;
    }
    const quint32 metaLen = qFromLittleEndian<quint32>(metaLenBytes.constData());
    if (static_cast<qint64>(metaLen) > in.size() - in.pos()) {
        if (error != nullptr) {
            *error = QStringLiteral("不是有效的网易云加密文件（元数据长度无效）");
        }
        return false;
    }
    qint64 afterMeta = in.pos() + static_cast<qint64>(metaLen);
    if (in.size() - afterMeta < 13) {
        if (error != nullptr) {
            *error = QStringLiteral("不是有效的网易云加密文件（元数据区不完整）");
        }
        return false;
    }
    if (!in.seek(afterMeta)) {
        if (error != nullptr) {
            *error = QStringLiteral("无法定位网易云元数据");
        }
        return false;
    }
    const QByteArray tail = in.read(13);
    if (tail.size() != 13) {
        if (error != nullptr) {
            *error = QStringLiteral("不是有效的网易云加密文件（元数据区不完整）");
        }
        return false;
    }
    // 元数据之后：CRC32(4) + Gap(5) + ImageSize(4) + Image(ImageSize) + 音频
    const quint32 imageSize = qFromLittleEndian<quint32>(tail.constData() + 9);
    const qint64 audioOffset = afterMeta + 13 + static_cast<qint64>(imageSize);
    if (audioOffset < afterMeta + 13 || audioOffset >= in.size()) {
        if (error != nullptr) {
            *error = QStringLiteral("不是有效的网易云加密文件（封面区或音频区损坏）");
        }
        return false;
    }
    parsed.audioOffset = audioOffset;
    if (!in.seek(audioOffset)) {
        if (error != nullptr) {
            *error = QStringLiteral("无法定位网易云音频数据");
        }
        return false;
    }
    *info = parsed;
    return true;
}

QString probeNcm(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    NcmInfo info;
    if (!parseNcm(file, &info, nullptr)) {
        return {};
    }
    QByteArray sample = file.read(512);
    if (sample.isEmpty()) {
        return {};
    }
    for (int i = 0; i < sample.size(); ++i) {
        sample[i] = static_cast<char>(static_cast<quint8>(sample.at(i))
                                      ^ static_cast<quint8>(info.keyBox.at(i & 0xFF)));
    }
    return sniffExtension(sample);
}

bool decryptNcm(const QString &sourcePath, const QString &targetPath,
                const std::atomic_bool &cancelled, qint64 *bytesWritten, QString *error)
{
    QFile in(sourcePath);
    if (!in.open(QIODevice::ReadOnly)) {
        if (error != nullptr) {
            *error = QStringLiteral("无法读取源文件");
        }
        return false;
    }
    NcmInfo info;
    if (!parseNcm(in, &info, error)) {
        return false;
    }
    const qint64 audioSize = in.size() - info.audioOffset;
    if (audioSize <= 0) {
        if (error != nullptr) {
            *error = QStringLiteral("文件里没有音频数据");
        }
        return false;
    }

    QSaveFile out(targetPath);
    if (!out.open(QIODevice::WriteOnly)) {
        if (error != nullptr) {
            *error = QStringLiteral("无法创建输出文件：%1").arg(out.errorString());
        }
        return false;
    }

    qint64 total = 0;
    while (total < audioSize) {
        if (cancelled.load()) {
            out.cancelWriting();
            if (error != nullptr) {
                *error = QStringLiteral("已停止");
            }
            return false;
        }
        QByteArray chunk = in.read(qMin(kChunkSize, audioSize - total));
        if (chunk.isEmpty()) {
            out.cancelWriting();
            if (error != nullptr) {
                *error = QStringLiteral("读取源文件失败");
            }
            return false;
        }
        for (int i = 0; i < chunk.size(); ++i) {
            const int keyIndex = static_cast<int>((total + i) & 0xFF);
            chunk[i] = static_cast<char>(static_cast<quint8>(chunk.at(i))
                                         ^ static_cast<quint8>(info.keyBox.at(keyIndex)));
        }
        if (out.write(chunk) != chunk.size()) {
            out.cancelWriting();
            if (error != nullptr) {
                *error = QStringLiteral("写入输出文件失败");
            }
            return false;
        }
        total += chunk.size();
    }

    if (!out.commit()) {
        if (error != nullptr) {
            *error = QStringLiteral("保存输出文件失败：%1").arg(out.errorString());
        }
        return false;
    }
    if (bytesWritten != nullptr) {
        *bytesWritten = total;
    }
    return true;
}

// ------------------------------------------------------------------ 酷我 KWM

const quint8 kKwmMagic1[16] = {0x79, 0x65, 0x65, 0x6C, 0x69, 0x6F, 0x6E, 0x2D,
                               0x6B, 0x75, 0x77, 0x6F, 0x2D, 0x74, 0x6D, 0x65};
const quint8 kKwmMagic2[16] = {0x79, 0x65, 0x65, 0x6C, 0x69, 0x6F, 0x6E, 0x2D,
                               0x6B, 0x75, 0x77, 0x6F, 0x00, 0x00, 0x00, 0x00};
const QByteArray kKwmPreDefinedKey = QByteArrayLiteral("MoOtOiTvINGwd2E6n0E1i7L5t2IoOoNk");

bool buildKwmMask(const QByteArray &head, quint8 mask[32], QString *error)
{
    if (head.size() < 0x400) {
        if (error != nullptr) {
            *error = QStringLiteral("不是有效的酷我加密文件（文件过短）");
        }
        return false;
    }
    const bool magicOk = std::memcmp(head.constData(), kKwmMagic1, 16) == 0
                         || std::memcmp(head.constData(), kKwmMagic2, 16) == 0;
    if (!magicOk) {
        if (error != nullptr) {
            *error = QStringLiteral("不是有效的酷我加密文件（文件头不匹配）");
        }
        return false;
    }
    const quint64 keyValue = qFromLittleEndian<quint64>(head.constData() + 0x18);
    QByteArray keyRaw = QByteArray::number(keyValue);
    if (keyRaw.isEmpty()) {
        keyRaw = QByteArrayLiteral("0");
    }
    QByteArray keyStr;
    while (keyStr.size() < 32) {
        keyStr.append(keyRaw);
    }
    keyStr = keyStr.left(32);
    for (int i = 0; i < 32; ++i) {
        mask[i] = static_cast<quint8>(keyStr.at(i)) ^ static_cast<quint8>(kKwmPreDefinedKey.at(i));
    }
    return true;
}

QString probeKwm(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    const QByteArray head = file.read(0x400);
    quint8 mask[32];
    if (!buildKwmMask(head, mask, nullptr) || !file.seek(0x400)) {
        return {};
    }
    QByteArray sample = file.read(512);
    if (sample.isEmpty()) {
        return {};
    }
    for (int i = 0; i < sample.size(); ++i) {
        sample[i] = static_cast<char>(static_cast<quint8>(sample.at(i)) ^ mask[i % 32]);
    }
    return sniffExtension(sample);
}

bool decryptKwm(const QString &sourcePath, const QString &targetPath,
                const std::atomic_bool &cancelled, qint64 *bytesWritten, QString *error)
{
    QFile in(sourcePath);
    if (!in.open(QIODevice::ReadOnly)) {
        if (error != nullptr) {
            *error = QStringLiteral("无法读取源文件");
        }
        return false;
    }
    const qint64 fileSize = in.size();
    const QByteArray head = in.read(0x400);
    quint8 mask[32];
    if (!buildKwmMask(head, mask, error)) {
        return false;
    }
    const qint64 audioSize = fileSize - 0x400;
    if (audioSize <= 0) {
        if (error != nullptr) {
            *error = QStringLiteral("文件里没有音频数据");
        }
        return false;
    }

    QSaveFile out(targetPath);
    if (!out.open(QIODevice::WriteOnly)) {
        if (error != nullptr) {
            *error = QStringLiteral("无法创建输出文件：%1").arg(out.errorString());
        }
        return false;
    }

    qint64 total = 0;
    while (total < audioSize) {
        if (cancelled.load()) {
            out.cancelWriting();
            if (error != nullptr) {
                *error = QStringLiteral("已停止");
            }
            return false;
        }
        QByteArray chunk = in.read(qMin(kChunkSize, audioSize - total));
        if (chunk.isEmpty()) {
            out.cancelWriting();
            if (error != nullptr) {
                *error = QStringLiteral("读取源文件失败");
            }
            return false;
        }
        for (int i = 0; i < chunk.size(); ++i) {
            chunk[i] = static_cast<char>(static_cast<quint8>(chunk.at(i))
                                         ^ mask[(total + i) % 32]);
        }
        if (out.write(chunk) != chunk.size()) {
            out.cancelWriting();
            if (error != nullptr) {
                *error = QStringLiteral("写入输出文件失败");
            }
            return false;
        }
        total += chunk.size();
    }

    if (!out.commit()) {
        if (error != nullptr) {
            *error = QStringLiteral("保存输出文件失败：%1").arg(out.errorString());
        }
        return false;
    }
    if (bytesWritten != nullptr) {
        *bytesWritten = total;
    }
    return true;
}

// ------------------------------------------------------------------ 喜马拉雅 / 虾米 XM

QString xmExtension(const QByteArray &head)
{
    if (head.size() < 0x10 || !head.startsWith(QByteArrayLiteral("ifmt"))
        || static_cast<quint8>(head.at(8)) != 0xFE || static_cast<quint8>(head.at(9)) != 0xFE
        || static_cast<quint8>(head.at(10)) != 0xFE || static_cast<quint8>(head.at(11)) != 0xFE) {
        return {};
    }
    const QByteArray type = head.mid(4, 4);
    if (type == QByteArrayLiteral(" WAV")) {
        return QStringLiteral(".wav");
    }
    if (type == QByteArrayLiteral("FLAC")) {
        return QStringLiteral(".flac");
    }
    if (type == QByteArrayLiteral(" MP3")) {
        return QStringLiteral(".mp3");
    }
    if (type == QByteArrayLiteral(" A4M")) {
        return QStringLiteral(".m4a");
    }
    return {};
}

QString probeXm(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    const QByteArray head = file.read(0x10);
    return xmExtension(head);
}

bool decryptXm(const QString &sourcePath, const QString &targetPath,
               const std::atomic_bool &cancelled, qint64 *bytesWritten, QString *error)
{
    QFile in(sourcePath);
    if (!in.open(QIODevice::ReadOnly)) {
        if (error != nullptr) {
            *error = QStringLiteral("无法读取源文件");
        }
        return false;
    }
    const qint64 fileSize = in.size();
    const QByteArray head = in.read(0x10);
    if (xmExtension(head).isEmpty()) {
        if (error != nullptr) {
            *error = QStringLiteral("不是有效的 XM 加密文件（文件头不匹配）");
        }
        return false;
    }
    const quint32 dataOffset = static_cast<quint8>(head.at(0x0C))
                               | (static_cast<quint32>(static_cast<quint8>(head.at(0x0D))) << 8)
                               | (static_cast<quint32>(static_cast<quint8>(head.at(0x0E))) << 16);
    const quint8 key = static_cast<quint8>(head.at(0x0F));
    const qint64 audioSize = fileSize - 0x10;
    if (static_cast<qint64>(dataOffset) > audioSize) {
        if (error != nullptr) {
            *error = QStringLiteral("不是有效的 XM 加密文件（数据偏移无效）");
        }
        return false;
    }

    QSaveFile out(targetPath);
    if (!out.open(QIODevice::WriteOnly)) {
        if (error != nullptr) {
            *error = QStringLiteral("无法创建输出文件：%1").arg(out.errorString());
        }
        return false;
    }

    qint64 total = 0;
    while (total < audioSize) {
        if (cancelled.load()) {
            out.cancelWriting();
            if (error != nullptr) {
                *error = QStringLiteral("已停止");
            }
            return false;
        }
        QByteArray chunk = in.read(qMin(kChunkSize, audioSize - total));
        if (chunk.isEmpty()) {
            out.cancelWriting();
            if (error != nullptr) {
                *error = QStringLiteral("读取源文件失败");
            }
            return false;
        }
        for (int i = 0; i < chunk.size(); ++i) {
            const qint64 pos = total + i;
            if (pos >= static_cast<qint64>(dataOffset)) {
                const quint8 c = static_cast<quint8>(chunk.at(i));
                chunk[i] = static_cast<char>(static_cast<quint8>((c - key) & 0xFF) ^ 0xFF);
            }
        }
        if (out.write(chunk) != chunk.size()) {
            out.cancelWriting();
            if (error != nullptr) {
                *error = QStringLiteral("写入输出文件失败");
            }
            return false;
        }
        total += chunk.size();
    }

    if (!out.commit()) {
        if (error != nullptr) {
            *error = QStringLiteral("保存输出文件失败：%1").arg(out.errorString());
        }
        return false;
    }
    if (bytesWritten != nullptr) {
        *bytesWritten = total;
    }
    return true;
}

}  // namespace

Kind kindForPath(const QString &path)
{
    const QString suffix = QFileInfo(path).suffix().toLower();
    if (suffix == QLatin1String("mflac") || suffix == QLatin1String("mflac0")
        || suffix == QLatin1String("mgg") || suffix == QLatin1String("mgg1")) {
        return Kind::QQ;
    }
    if (suffix == QLatin1String("kgm") || suffix == QLatin1String("kgma")) {
        return Kind::Kgm;
    }
    if (suffix == QLatin1String("vpr")) {
        return Kind::Vpr;
    }
    if (suffix == QLatin1String("ncm")) {
        return Kind::Ncm;
    }
    if (suffix == QLatin1String("kwm")) {
        return Kind::Kwm;
    }
    if (suffix == QLatin1String("xm")) {
        return Kind::Xm;
    }
    return Kind::Unsupported;
}

bool isNative(Kind kind)
{
    return kind == Kind::Kgm || kind == Kind::Vpr || kind == Kind::Ncm || kind == Kind::Kwm
           || kind == Kind::Xm;
}

QString displayName(Kind kind)
{
    switch (kind) {
    case Kind::QQ:
        return QStringLiteral("QQ 音乐");
    case Kind::Kgm:
    case Kind::Vpr:
        return QStringLiteral("酷狗音乐");
    case Kind::Ncm:
        return QStringLiteral("网易云音乐");
    case Kind::Kwm:
        return QStringLiteral("酷我音乐");
    case Kind::Xm:
        return QStringLiteral("喜马拉雅/虾米");
    default:
        return {};
    }
}

QStringList supportedSuffixes()
{
    return {QStringLiteral("mflac"), QStringLiteral("mflac0"), QStringLiteral("mgg"),
            QStringLiteral("mgg1"),  QStringLiteral("kgm"),    QStringLiteral("kgma"),
            QStringLiteral("vpr"),   QStringLiteral("ncm"),    QStringLiteral("kwm"),
            QStringLiteral("xm")};
}

QString probeExtension(const QString &path)
{
    switch (kindForPath(path)) {
    case Kind::Kgm:
        return probeKgm(path, Kind::Kgm);
    case Kind::Vpr:
        return probeKgm(path, Kind::Vpr);
    case Kind::Ncm:
        return probeNcm(path);
    case Kind::Kwm:
        return probeKwm(path);
    case Kind::Xm:
        return probeXm(path);
    default:
        return {};
    }
}

bool decrypt(const QString &sourcePath, const QString &targetPath, Kind kind,
             const std::atomic_bool &cancelled, qint64 *bytesWritten, QString *error)
{
    switch (kind) {
    case Kind::Kgm:
    case Kind::Vpr:
        return decryptKgm(sourcePath, targetPath, kind, cancelled, bytesWritten, error);
    case Kind::Ncm:
        return decryptNcm(sourcePath, targetPath, cancelled, bytesWritten, error);
    case Kind::Kwm:
        return decryptKwm(sourcePath, targetPath, cancelled, bytesWritten, error);
    case Kind::Xm:
        return decryptXm(sourcePath, targetPath, cancelled, bytesWritten, error);
    default:
        if (error != nullptr) {
            *error = QStringLiteral("不支持的格式");
        }
        return false;
    }
}

bool looksLikeAudio(const QString &path, const QString &extension)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }
    const QByteArray head = file.read(16);
    const QString actual = sniffExtension(head);
    if (actual.isEmpty()) {
        return false;
    }
    return actual.compare(extension, Qt::CaseInsensitive) == 0;
}

}  // namespace PlatformDecrypt