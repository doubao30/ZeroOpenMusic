#pragma once

#include <QString>
#include <QStringList>

/// 输出文件名格式（数值与界面设置里的单选项一一对应）。
enum class NameFormat {
    ArtistTitleAlt = 0, ///< “歌词+歌曲”：歌词下载已移除，按「歌手 - 歌名」处理
    ArtistTitle = 1,    ///< 歌手+歌名
    TitleArtist = 2,    ///< 歌名+歌手（QQ 音乐下载文件的默认顺序）
};

namespace FileNaming {

/// 设置界面里显示的三个选项名称（顺序即 NameFormat 的 0/1/2）。
QStringList formatLabels();

/// 是否是受支持的加密音频后缀
/// （QQ 音乐 .mflac/.mflac0/.mgg/.mgg1；酷狗 .kgm/.kgma/.vpr；
///  网易云 .ncm；酷我 .kwm；喜马拉雅/虾米 .xm）。
bool isSupportedFile(const QString &path);

/// 源文件对应的通用音频后缀（如 .flac / .ogg / .mp3 / .m4a / .wav）；不支持时返回空字符串。
QString extensionFor(const QString &sourcePath);

/// 去掉文件名末尾的音质后缀，如 _EM / _EG / _SQ / _H。
QString stripQualitySuffix(const QString &stem);

/// 按设置里的格式重排文件名。
/// artistFirst 为 false 时源文件名按 QQ 音乐的「歌名 - 歌手」解析；
/// 为 true 时按其他平台常见的「歌手 - 歌名」解析。
QString formatStem(const QString &stem, int format, bool artistFirst = false);

/// 源文件 → 输出文件名的完整示例，如「周深 - Enough.flac」。
QString targetFileName(const QString &sourcePath, int format);

}  // namespace FileNaming