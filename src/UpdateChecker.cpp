#include "UpdateChecker.h"

#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>

namespace {

constexpr int kCheckTimeoutMs = 15000;

QString stripMarkdownInline(QString text)
{
    text.remove(QStringLiteral("**"));
    text.remove(QStringLiteral("__"));
    text.remove(QStringLiteral("`"));
    return text;
}

}  // namespace

UpdateChecker::UpdateChecker(QObject *parent)
    : QObject(parent)
    , m_manager(new QNetworkAccessManager(this))
{
}

UpdateChecker::~UpdateChecker()
{
    for (QNetworkReply *reply : m_pendingReplies) {
        if (reply != nullptr) {
            reply->abort();
        }
    }
    if (m_downloadReply != nullptr) {
        m_downloadReply->abort();
    }
    if (m_downloadFile != nullptr) {
        m_downloadFile->close();
        m_downloadFile->deleteLater();
    }
}

QString UpdateChecker::currentVersion() const
{
    const QString overrideVersion = qEnvironmentVariable("ZERO_OM_CURRENT_VERSION").trimmed();
    if (!overrideVersion.isEmpty()) {
        return normalizeVersion(overrideVersion);
    }
    return normalizeVersion(QString::fromLatin1(APP_VERSION));
}

bool UpdateChecker::portable() const
{
    const QString overridePortable = qEnvironmentVariable("ZERO_OM_PORTABLE").trimmed();
    if (!overridePortable.isEmpty()) {
        return overridePortable == QStringLiteral("1") || overridePortable.compare(QStringLiteral("true"), Qt::CaseInsensitive) == 0;
    }
    return QFileInfo::exists(QCoreApplication::applicationDirPath() + QStringLiteral("/portable.marker"));
}

QUrl UpdateChecker::latestReleaseUrl(bool gitee)
{
    if (gitee) {
        return QUrl(QStringLiteral("https://gitee.com/api/v5/repos/zeroapp/ZeroOpenMusic/releases/latest"));
    }
    return QUrl(QStringLiteral("https://api.github.com/repos/doubao30/ZeroOpenMusic/releases/latest"));
}

QString UpdateChecker::normalizeVersion(QString version)
{
    version = version.trimmed();
    while (version.startsWith(QLatin1Char('v'), Qt::CaseInsensitive)) {
        version.remove(0, 1);
    }
    const QStringList parts = version.split(QLatin1Char('-'));
    return parts.isEmpty() ? version : parts.first().trimmed();
}

bool UpdateChecker::versionGreater(const QString &a, const QString &b)
{
    const QStringList pa = normalizeVersion(a).split(QLatin1Char('.'));
    const QStringList pb = normalizeVersion(b).split(QLatin1Char('.'));
    const int count = qMax(pa.size(), pb.size());
    for (int i = 0; i < count; ++i) {
        const int va = i < pa.size() ? pa.at(i).toInt() : 0;
        const int vb = i < pb.size() ? pb.at(i).toInt() : 0;
        if (va != vb) {
            return va > vb;
        }
    }
    return false;
}

QString UpdateChecker::plainNotes(const QString &markdown)
{
    QStringList output;
    const QStringList lines = markdown.split(QLatin1Char('\n'));
    for (QString line : lines) {
        const QString trimmed = line.trimmed();
        if (trimmed.startsWith(QStringLiteral("### "))) {
            output.append(QStringLiteral("【%1】").arg(stripMarkdownInline(trimmed.mid(4)).trimmed()));
        } else if (trimmed.startsWith(QStringLiteral("## "))) {
            output.append(QStringLiteral("【%1】").arg(stripMarkdownInline(trimmed.mid(3)).trimmed()));
        } else if (trimmed.startsWith(QStringLiteral("# "))) {
            output.append(stripMarkdownInline(trimmed.mid(2)).trimmed());
        } else if (trimmed.startsWith(QStringLiteral("- ")) || trimmed.startsWith(QStringLiteral("* "))) {
            output.append(QStringLiteral("• %1").arg(stripMarkdownInline(trimmed.mid(2)).trimmed()));
        } else if (trimmed.startsWith(QLatin1Char('|'))) {
            continue;
        } else {
            output.append(stripMarkdownInline(trimmed));
        }
    }
    QString result;
    bool previousBlank = false;
    for (const QString &line : output) {
        const bool blank = line.trimmed().isEmpty();
        if (blank && previousBlank) {
            continue;
        }
        if (!result.isEmpty()) {
            result.append(QLatin1Char('\n'));
        }
        result.append(line);
        previousBlank = blank;
    }
    return result.trimmed();
}

void UpdateChecker::checkForUpdates()
{
    if (m_checking) {
        return;
    }
    m_updateAvailable = false;
    m_latestVersion.clear();
    m_releaseTitle.clear();
    m_releaseNotes.clear();
    m_releasePageUrl.clear();
    m_downloadUrl.clear();
    m_downloadUrls.clear();
    m_downloadSourceLabel.clear();
    m_downloadFinished = false;
    m_checkMessage.clear();
    m_results.clear();
    m_pendingReplies.clear();
    m_checking = true;
    emit updateChanged();
    emit stateChanged();

    if (qEnvironmentVariableIsSet("ZERO_OM_SKIP_UPDATE")) {
        m_checking = false;
        m_checkMessage = QStringLiteral("已跳过更新检查（测试模式）");
        emit stateChanged();
        return;
    }

    fetchRelease(latestReleaseUrl(false), QStringLiteral("GitHub"));
    fetchRelease(latestReleaseUrl(true), QStringLiteral("Gitee"));

    QTimer::singleShot(kCheckTimeoutMs, this, [this]() {
        if (!m_checking) {
            return;
        }
        for (QNetworkReply *reply : std::as_const(m_pendingReplies)) {
            if (reply != nullptr && reply->isRunning()) {
                reply->abort();
            }
        }
        finishCheck();
    });
}

void UpdateChecker::fetchRelease(const QUrl &url, const QString &source)
{
    QNetworkRequest request(url);
    request.setRawHeader("User-Agent", QByteArray("ZeroOpenMusic/") + APP_VERSION);
    request.setRawHeader("Accept", "application/vnd.github+json, application/json");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    QNetworkReply *reply = m_manager->get(request);
    reply->setProperty("source", source);
    m_pendingReplies.append(reply);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() { onReplyFinished(reply); });
}

UpdateChecker::ReleaseInfo UpdateChecker::parseRelease(const QByteArray &data, const QString &source) const
{
    ReleaseInfo info;
    info.source = source;
    QJsonParseError error{};
    const QJsonDocument doc = QJsonDocument::fromJson(data, &error);
    if (error.error != QJsonParseError::NoError || !doc.isObject()) {
        return info;
    }
    const QJsonObject root = doc.object();
    info.version = normalizeVersion(root.value(QStringLiteral("tag_name")).toString().trimmed());
    if (info.version.isEmpty()) {
        info.version = normalizeVersion(root.value(QStringLiteral("name")).toString().trimmed());
    }
    if (info.version.isEmpty()) {
        return info;
    }
    info.title = root.value(QStringLiteral("name")).toString().trimmed();
    if (info.title.isEmpty()) {
        info.title = QStringLiteral("Zero Open Music v%1").arg(info.version);
    }
    info.notes = root.value(QStringLiteral("body")).toString();
    info.pageUrl = root.value(QStringLiteral("html_url")).toString();
    if (info.pageUrl.isEmpty()) {
        info.pageUrl = source == QStringLiteral("Gitee")
            ? QStringLiteral("https://gitee.com/zeroapp/ZeroOpenMusic/releases/tag/v%1").arg(info.version)
            : QStringLiteral("https://github.com/doubao30/ZeroOpenMusic/releases/tag/v%1").arg(info.version);
    }

    const QJsonArray assets = root.value(QStringLiteral("assets")).toArray();
    for (const QJsonValue &value : assets) {
        const QJsonObject asset = value.toObject();
        const QString name = asset.value(QStringLiteral("name")).toString();
        QString url = asset.value(QStringLiteral("browser_download_url")).toString();
        if (url.isEmpty()) {
            url = asset.value(QStringLiteral("download_url")).toString();
        }
        if (url.isEmpty() || name.isEmpty()) {
            continue;
        }
        const QString lower = name.toLower();
        if (lower.endsWith(QStringLiteral(".exe")) && lower.contains(QStringLiteral("setup"))) {
            if (info.setupUrl.isEmpty()) {
                info.setupUrl = url;
            }
        } else if (lower.endsWith(QStringLiteral(".zip")) && lower.contains(QStringLiteral("portable"))) {
            if (info.portableUrl.isEmpty()) {
                info.portableUrl = url;
            }
        }
    }
    info.valid = true;
    return info;
}

void UpdateChecker::onReplyFinished(QNetworkReply *reply)
{
    if (reply == nullptr) {
        return;
    }
    const QString source = reply->property("source").toString();
    const QNetworkReply::NetworkError netError = reply->error();
    const QByteArray data = reply->readAll();
    const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    m_pendingReplies.removeAll(reply);
    reply->deleteLater();

    if (netError == QNetworkReply::NoError && (httpStatus == 0 || httpStatus == 200)) {
        ReleaseInfo info = parseRelease(data, source);
        if (info.valid) {
            m_results.append(info);
        }
    }
    if (m_pendingReplies.isEmpty()) {
        finishCheck();
    }
}

void UpdateChecker::finishCheck()
{
    if (!m_checking) {
        return;
    }
    m_checking = false;

    ReleaseInfo best;
    for (const ReleaseInfo &item : std::as_const(m_results)) {
        if (!item.valid) {
            continue;
        }
        if (!best.valid || versionGreater(item.version, best.version)
            || (item.version == best.version && item.source == QStringLiteral("Gitee"))) {
            best = item;
        }
    }

    const QString current = currentVersion();
    if (best.valid && versionGreater(best.version, current)) {
        m_updateAvailable = true;
        m_latestVersion = best.version;
        m_releaseTitle = best.title;
        m_releaseNotes = plainNotes(best.notes);
        if (m_releaseNotes.isEmpty()) {
            m_releaseNotes = QStringLiteral("新版本 v%1 已发布，请前往发布页面查看更新内容。").arg(best.version);
        }
        m_downloadUrls.clear();
        QString giteeUrl;
        QString githubUrl;
        QString giteePage;
        QString githubPage;
        for (const ReleaseInfo &item : std::as_const(m_results)) {
            if (!item.valid || item.version != best.version) {
                continue;
            }
            const QString assetUrl = portable() ? item.portableUrl : item.setupUrl;
            if (item.source == QStringLiteral("Gitee")) {
                giteeUrl = assetUrl;
                giteePage = item.pageUrl;
            } else if (item.source == QStringLiteral("GitHub")) {
                githubUrl = assetUrl;
                githubPage = item.pageUrl;
            }
        }
        // 资产没有出现在 API 返回里时，按固定命名规则补全
        const QString assetFile = portable()
            ? QStringLiteral("ZeroOpenMusic_v%1-portable-win64.zip").arg(best.version)
            : QStringLiteral("ZeroOpenMusic_v%1_Setup.exe").arg(best.version);
        if (giteeUrl.isEmpty()) {
            giteeUrl = QStringLiteral("https://gitee.com/zeroapp/ZeroOpenMusic/releases/download/v%1/%2").arg(best.version, assetFile);
        }
        if (githubUrl.isEmpty()) {
            githubUrl = QStringLiteral("https://github.com/doubao30/ZeroOpenMusic/releases/download/v%1/%2").arg(best.version, assetFile);
        }
        m_releasePageUrl = !giteePage.isEmpty() ? giteePage
            : (!githubPage.isEmpty() ? githubPage
               : QStringLiteral("https://gitee.com/zeroapp/ZeroOpenMusic/releases/tag/v%1").arg(best.version));
        // 挂载两个下载地址：优先 Gitee，Gitee 用不了再回退 GitHub
        if (!giteeUrl.isEmpty()) {
            m_downloadUrls.append(giteeUrl);
        }
        if (!githubUrl.isEmpty() && githubUrl != giteeUrl) {
            m_downloadUrls.append(githubUrl);
        }
        m_downloadUrl = m_downloadUrls.isEmpty() ? QString() : m_downloadUrls.first();
        m_checkMessage = QStringLiteral("发现新版本 v%1").arg(best.version);
        emit updateChanged();
        emit stateChanged();
        emit updateFound(m_latestVersion, m_releaseNotes);
    } else if (best.valid) {
        m_checkMessage = QStringLiteral("当前已是最新版本 v%1").arg(current);
        emit updateChanged();
        emit stateChanged();
    } else {
        m_checkMessage = QStringLiteral("检查更新失败，可稍后重试");
        emit updateChanged();
        emit stateChanged();
    }
}

void UpdateChecker::openReleasePage()
{
    QString url = m_releasePageUrl;
    if (url.isEmpty()) {
        url = QStringLiteral("https://gitee.com/zeroapp/ZeroOpenMusic/releases");
    }
    QDesktopServices::openUrl(QUrl(url));
}

void UpdateChecker::openDownloadFolder()
{
    QString dirPath = m_downloadPath.isEmpty() ? QCoreApplication::applicationDirPath() : QFileInfo(m_downloadPath).absolutePath();
    QDesktopServices::openUrl(QUrl::fromLocalFile(dirPath));
}

void UpdateChecker::downloadAndInstall()
{
    if (m_downloading || m_downloadFinished) {
        return;
    }
    if (m_downloadUrls.isEmpty()) {
        openReleasePage();
        return;
    }

    m_downloadError = false;
    m_downloadFinished = false;
    m_downloadText.clear();
    m_downloadProgress = 0.0;
    m_downloadIndex = 0;

    if (portable()) {
        const QString dirPath = QCoreApplication::applicationDirPath();
        QDir dir(dirPath);
        dir.mkpath(QStringLiteral("."));
        m_downloadPath = dir.filePath(QStringLiteral("Zero Open Music_%1.zip").arg(m_latestVersion));
    } else {
        QString dirPath = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
        if (dirPath.trimmed().isEmpty()) {
            dirPath = QDir::tempPath();
        }
        QDir().mkpath(dirPath);
        m_downloadPath = QDir(dirPath).filePath(QStringLiteral("ZeroOpenMusic_v%1_Setup.exe").arg(m_latestVersion));
    }

    m_downloading = true;
    emit downloadChanged();
    startDownloadAttempt();
}

void UpdateChecker::startDownloadAttempt()
{
    if (m_downloadIndex >= m_downloadUrls.size()) {
        m_downloading = false;
        m_downloadError = true;
        m_downloadProgress = 0.0;
        m_downloadText = portable()
            ? QStringLiteral("Gitee 与 GitHub 均下载失败，请打开仓库发布页手动下载")
            : QStringLiteral("下载失败，请打开仓库发布页手动下载");
        emit downloadChanged();
        return;
    }

    const QString url = m_downloadUrls.at(m_downloadIndex);
    const bool isGitee = url.contains(QStringLiteral("gitee.com"), Qt::CaseInsensitive);
    m_downloadSourceLabel = isGitee ? QStringLiteral("Gitee") : QStringLiteral("GitHub");
    if (m_downloadIndex > 0) {
        m_downloadProgress = 0.0;
        m_downloadText = QStringLiteral("Gitee 下载失败，正在改用 GitHub 下载…");
        emit downloadChanged();
    }

    QFile::remove(m_downloadPath);
    m_downloadFile = new QFile(m_downloadPath, this);
    if (!m_downloadFile->open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        m_downloadFile->deleteLater();
        m_downloadFile = nullptr;
        m_downloadIndex++;
        startDownloadAttempt();
        return;
    }

    QNetworkRequest request{QUrl(url)};
    request.setRawHeader("User-Agent", QByteArray("ZeroOpenMusic/") + APP_VERSION);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    m_downloadReply = m_manager->get(request);
    connect(m_downloadReply, &QNetworkReply::downloadProgress, this,
            [this](qint64 received, qint64 total) {
                if (total > 0) {
                    m_downloadProgress = qBound(0.0, double(received) / double(total), 1.0);
                } else {
                    m_downloadProgress = -1.0;
                }
                m_downloadText = portable()
                    ? QStringLiteral("正在从 %1 下载便携版更新包…").arg(m_downloadSourceLabel)
                    : QStringLiteral("正在从 %1 下载安装包…").arg(m_downloadSourceLabel);
                emit downloadChanged();
            });
    connect(m_downloadReply, &QNetworkReply::readyRead, this, [this]() {
        if (m_downloadReply != nullptr && m_downloadFile != nullptr) {
            m_downloadFile->write(m_downloadReply->readAll());
        }
    });
    connect(m_downloadReply, &QNetworkReply::finished, this, [this]() {
        QNetworkReply *reply = m_downloadReply;
        if (reply == nullptr) {
            return;
        }
        if (m_downloadFile != nullptr) {
            m_downloadFile->write(reply->readAll());
            m_downloadFile->close();
            m_downloadFile->deleteLater();
            m_downloadFile = nullptr;
        }
        const bool ok = reply->error() == QNetworkReply::NoError;
        const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const qint64 size = QFileInfo(m_downloadPath).size();
        reply->deleteLater();
        m_downloadReply = nullptr;
        const bool success = ok && (httpStatus == 0 || (httpStatus >= 200 && httpStatus < 300)) && size > 1024 * 1024;

        if (success) {
            m_downloadProgress = 1.0;
            if (portable()) {
                m_downloading = false;
                m_downloadFinished = true;
                m_downloadText = QStringLiteral("便携版更新包已下载到当前软件文件夹：%1").arg(m_downloadPath);
                emit downloadChanged();
            } else {
                m_downloadText = QStringLiteral("安装包下载完成，正在启动安装程序…");
                emit downloadChanged();
                const QString path = m_downloadPath;
                QTimer::singleShot(300, this, [path]() {
                    QDesktopServices::openUrl(QUrl::fromLocalFile(path));
                });
                QTimer::singleShot(1500, qApp, &QCoreApplication::quit);
            }
            return;
        }

        QFile::remove(m_downloadPath);
        m_downloadIndex++;
        if (m_downloadIndex < m_downloadUrls.size()) {
            startDownloadAttempt();
        } else {
            m_downloading = false;
            m_downloadError = true;
            m_downloadProgress = 0.0;
            m_downloadText = portable()
                ? QStringLiteral("Gitee 与 GitHub 均下载失败，请打开仓库发布页手动下载")
                : QStringLiteral("下载失败，请打开仓库发布页手动下载");
            emit downloadChanged();
        }
    });

    m_downloadText = QStringLiteral("正在连接 %1 下载服务器…").arg(m_downloadSourceLabel);
    emit downloadChanged();
}
