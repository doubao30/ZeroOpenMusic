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
    // 只取 x.y.z 部分，兼容 v1.5.0-beta 之类的 tag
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
            // 更新说明里可能附带下载资产表格，对话框里不展开表格
            continue;
        } else {
            output.append(stripMarkdownInline(trimmed));
        }
    }
    // 压缩多余空行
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
    // 每次检查前重置结果，确保手动再次检查时仍能弹出提示框
    m_updateAvailable = false;
    m_latestVersion.clear();
    m_releaseTitle.clear();
    m_releaseNotes.clear();
    m_releasePageUrl.clear();
    m_downloadUrl.clear();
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

    // 网络异常时不让检查状态无限期悬挂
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

    // 优先选择安装版 Setup.exe；没有则回退到任意 .exe，再回退到发布页
    const QJsonArray assets = root.value(QStringLiteral("assets")).toArray();
    QString fallbackExe;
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
        if (name.endsWith(QStringLiteral(".exe"), Qt::CaseInsensitive)
            && name.contains(QStringLiteral("Setup"), Qt::CaseInsensitive)) {
            info.downloadUrl = url;
            break;
        }
        if (fallbackExe.isEmpty() && name.endsWith(QStringLiteral(".exe"), Qt::CaseInsensitive)) {
            fallbackExe = url;
        }
    }
    if (info.downloadUrl.isEmpty()) {
        info.downloadUrl = fallbackExe;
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
        if (!best.valid || versionGreater(item.version, best.version)) {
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
        m_releasePageUrl = best.pageUrl;
        m_downloadUrl = best.downloadUrl;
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

void UpdateChecker::downloadAndInstall()
{
    if (m_downloading) {
        return;
    }
    if (m_downloadUrl.isEmpty()) {
        openReleasePage();
        return;
    }

    m_downloadError = false;
    m_downloadText.clear();
    m_downloadProgress = 0.0;

    QString suffix = m_latestVersion.isEmpty() ? QStringLiteral("latest") : m_latestVersion;
    QString dirPath = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
    if (dirPath.trimmed().isEmpty()) {
        dirPath = QDir::tempPath();
    }
    QDir().mkpath(dirPath);
    m_downloadPath = QDir(dirPath).filePath(QStringLiteral("ZeroOpenMusic_v%1_Setup.exe").arg(suffix));
    QFile::remove(m_downloadPath);

    m_downloadFile = new QFile(m_downloadPath, this);
    if (!m_downloadFile->open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        m_downloadFile->deleteLater();
        m_downloadFile = nullptr;
        m_downloadError = true;
        m_downloadText = QStringLiteral("无法保存安装包，请打开下载页手动下载");
        emit downloadChanged();
        return;
    }

    QNetworkRequest request{QUrl(m_downloadUrl)};
    request.setRawHeader("User-Agent", QByteArray("ZeroOpenMusic/") + APP_VERSION);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    m_downloadReply = m_manager->get(request);
    connect(m_downloadReply, &QNetworkReply::downloadProgress, this,
            [this](qint64 received, qint64 total) {
                if (total > 0) {
                    m_downloadProgress = qBound(0.0, double(received) / double(total), 1.0);
                } else {
                    m_downloadProgress = -1.0;  // 不确定进度
                }
                m_downloadText = QStringLiteral("正在下载安装包…");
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
        m_downloading = false;

        if (ok && (httpStatus == 0 || httpStatus == 200 || httpStatus == 302) && size > 1024 * 1024) {
            m_downloadProgress = 1.0;
            m_downloadText = QStringLiteral("安装包下载完成，正在启动安装程序…");
            emit downloadChanged();
            const QString path = m_downloadPath;
            QTimer::singleShot(300, this, [path]() {
                QDesktopServices::openUrl(QUrl::fromLocalFile(path));
            });
            QTimer::singleShot(1500, qApp, &QCoreApplication::quit);
        } else {
            QFile::remove(m_downloadPath);
            m_downloadError = true;
            m_downloadProgress = 0.0;
            m_downloadText = QStringLiteral("下载失败，请打开仓库发布页手动下载");
            emit downloadChanged();
        }
    });

    m_downloading = true;
    m_downloadText = QStringLiteral("正在连接下载服务器…");
    emit downloadChanged();
}
