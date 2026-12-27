#include "FileNaming.h"

#include "PlatformDecrypt.h"

#include <QFileInfo>
#include <QStringList>

namespace {

const QString kSeparator = QStringLiteral(" - ");

QString fallbackExtension(const QString &suffix)
{
    if (suffix == QLatin1String("kgma") || suffix == QLatin1String("vpr")
        || suffix == QLatin1String("kwm")) {
        return QStringLiteral(".flac");
    }
    if (suffix == QLatin1String("kgm") || suffix == QLatin1String("ncm")
        || suffix == QLatin1String("xm")) {
        return QStringLiteral(".mp3");
    }
    return {};
}

}  // namespace

QStringList FileNaming::formatLabels()
{
    return {
        QStringLiteral("歌词+歌曲"),
        QStringLiteral("歌手+歌名"),
        QStringLiteral("歌名+歌手"),
    };
}

bool FileNaming::isSupportedFile(const QString &path)
{
    return PlatformDecrypt::kindForPath(path) != PlatformDecrypt::Kind::Unsupported;
}

QString FileNaming::extensionFor(const QString &sourcePath)
{
    const QString suffix = QFileInfo(sourcePath).suffix().toLower();
    if (suffix == QLatin1String("mflac") || suffix == QLatin1String("mflac0")) {
        return QStringLiteral(".flac");
    }
    if (suffix == QLatin1String("mgg") || suffix == QLatin1String("mgg1")) {
        return QStringLiteral(".ogg");
    }
    if (PlatformDecrypt::kindForPath(sourcePath) != PlatformDecrypt::Kind::Unsupported) {
        const QString probed = PlatformDecrypt::probeExtension(sourcePath);
        if (!probed.isEmpty()) {
            return probed;
        }
        return fallbackExtension(suffix);
    }
    return {};
}

QString FileNaming::stripQualitySuffix(const QString &stem)
{
    static const QStringList known = {
        QStringLiteral("EM"), QStringLiteral("H"), QStringLiteral("L"),
        QStringLiteral("S"), QStringLiteral("SQ"), QStringLiteral("HQ"),
        QStringLiteral("F"), QStringLiteral("M"), QStringLiteral("EG"),
    };
    const int index = stem.lastIndexOf('_');
    if (index <= 0 || index + 1 >= stem.size()) {
        return stem;
    }
    const QString tail = stem.mid(index + 1);
    if (tail.size() > 3 || !known.contains(tail.toUpper())) {
        return stem;
    }
    return stem.left(index);
}

QString FileNaming::formatStem(const QString &stem, int format, bool artistFirst)
{
    const QString clean = stripQualitySuffix(stem.trimmed());
    // QQ 音乐下载的文件名是「歌名 - 歌手」，酷狗 / 网易云 / 酷我常见为「歌手 - 歌名」
    const int separator = clean.indexOf(kSeparator);
    if (separator <= 0) {
        return clean;
    }
    const QString first = clean.left(separator).trimmed();
    const QString second = clean.mid(separator + kSeparator.size()).trimmed();
    if (first.isEmpty() || second.isEmpty()) {
        return clean;
    }
    const QString title = artistFirst ? second : first;
    const QString artist = artistFirst ? first : second;

    // 0 = 歌词+歌曲（按 歌手+歌名 处理）；1 = 歌手+歌名；2 = 歌名+歌手
    if (format == static_cast<int>(NameFormat::TitleArtist)) {
        return title + kSeparator + artist;
    }
    return artist + kSeparator + title;
}

QString FileNaming::targetFileName(const QString &sourcePath, int format)
{
    const QFileInfo info(sourcePath);
    const QString extension = extensionFor(sourcePath);
    if (extension.isEmpty()) {
        return {};
    }
    const auto kind = PlatformDecrypt::kindForPath(sourcePath);
    const bool artistFirst = kind != PlatformDecrypt::Kind::QQ
                             && kind != PlatformDecrypt::Kind::Unsupported;
    const QString stem = formatStem(info.completeBaseName(), format, artistFirst);
    return stem + extension;
}