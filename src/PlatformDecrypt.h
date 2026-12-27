#pragma once

#include <QString>
#include <QStringList>

#include <atomic>

/// 多平台加密音频的离线解密实现。
///
/// QQ 音乐（.mflac/.mflac0/.mgg/.mgg1）仍然交给 OpenQQmusic 宿主 + QQMusicCommon.dll；
/// 其余平台（酷狗、网易云、酷我、喜马拉雅/虾米）在这里用内置算法纯离线解密，
/// 不依赖对应音乐客户端，也不需要联网。
namespace PlatformDecrypt {

enum class Kind {
    Unsupported,
    QQ,     ///< QQ 音乐 .mflac / .mflac0 / .mgg / .mgg1
    Kgm,    ///< 酷狗音乐 .kgm / .kgma
    Vpr,    ///< 酷狗音乐 .vpr（蝰蛇无损）
    Ncm,    ///< 网易云音乐 .ncm
    Kwm,    ///< 酷我音乐 .kwm
    Xm,     ///< 虾米 / 喜马拉雅 .xm
};

/// 根据后缀判断格式。
Kind kindForPath(const QString &path);

/// 是否为内置离线解密的非 QQ 格式。
bool isNative(Kind kind);

/// 平台显示名，如「酷狗音乐」。
QString displayName(Kind kind);

/// 所有支持的后缀（不带 *.），用于界面文件过滤器。
QStringList supportedSuffixes();

/// 探测源文件解密后真正的音频后缀（.flac/.mp3/.ogg/.m4a/.wav/.aac）。
/// 文件损坏或头部不合法时返回空字符串。
QString probeExtension(const QString &path);

/// 把非 QQ 加密文件解密到 targetPath。
/// cancelled 置 true 时尽快停止并删除半成品。
/// 成功返回 true，并写出 bytesWritten；失败时错误说明放在 error。
bool decrypt(const QString &sourcePath, const QString &targetPath, Kind kind,
             const std::atomic_bool &cancelled, qint64 *bytesWritten, QString *error);

/// 校验输出文件头是否与后缀一致，防止把坏文件当成功。
bool looksLikeAudio(const QString &path, const QString &extension);

}  // namespace PlatformDecrypt