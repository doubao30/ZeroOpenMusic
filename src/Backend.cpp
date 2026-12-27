#include "Backend.h"

#include "FileNaming.h"
#include "PlatformDecrypt.h"

#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QSettings>
#include <QStandardPaths>
#include <QStyleHints>
#include <QTimer>
#include <QUrl>

namespace {

const char *kOrganization = "ZeroOpenMusic";
const char *kApplication = "ZeroOpenMusic";
constexpr int kMaxLogChars = 400000;

/// 默认输出目录：系统的「音乐」文件夹（如 C:\Users\用户名\Music）。
QString defaultOutputDirectory()
{
    QString music = QStandardPaths::writableLocation(QStandardPaths::MusicLocation);
    if (music.trimmed().isEmpty()) {
        music = QDir(QDir::homePath()).filePath(QStringLiteral("Music"));
    }
    return QDir::cleanPath(music);
}

/// v1.2.0 及更早版本的默认输出目录（<exe 目录>/output），升级时自动迁移到「音乐」文件夹。
QString legacyOutputDirectory()
{
    return QDir::cleanPath(QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("output")));
}

}  // namespace

Backend::Backend(QObject *parent)
    : QObject(parent)
{
    loadSettings();
    setStatus(QStringLiteral("就绪"));

    connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, this,
            [this](Qt::ColorScheme) { emit darkModeChanged(); });

    appendLog(QStringLiteral("Zero Open Music v%1").arg(appVersion()));
    appendLog(QStringLiteral("[*] 功能：把各音乐软件的加密音频转换为通用格式"));
    appendLog(QStringLiteral("[*] 支持：QQ 音乐 .mflac / .mflac0 / .mgg / .mgg1；"
                             "酷狗 .kgm / .kgma / .vpr；网易云 .ncm；酷我 .kwm；喜马拉雅/虾米 .xm"));
    appendLog(QStringLiteral("[*] QQ 音乐解密方式：%1")
                  .arg(m_decryptMode == 1
                           ? QStringLiteral("客户端协同解密（需运行 QQ 音乐）")
                           : QStringLiteral("本地离线解密（无需 QQ 音乐）")));
    appendLog(QStringLiteral("[*] 选择文件 → 选择输出目录 → 开始转换"));
}

Backend::~Backend()
{
    if (m_worker != nullptr) {
        m_worker->cancel();
    }
}

QString Backend::appVersion() const
{
    return QString::fromLatin1(APP_VERSION);
}

bool Backend::darkMode() const
{
    return QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Dark;
}

// ------------------------------------------------------------------ 属性

void Backend::setOutputDir(const QString &value)
{
    if (m_outputDir == value) {
        return;
    }
    m_outputDir = value;
    saveSettings();
    emit outputDirChanged();
}

void Backend::setNameFormat(int value)
{
    if (value < 0 || value > 2) {
        value = 2;
    }
    if (m_nameFormat == value) {
        return;
    }
    m_nameFormat = value;
    saveSettings();
    emit nameFormatChanged();
}

void Backend::setSkipExisting(bool value)
{
    if (m_skipExisting == value) {
        return;
    }
    m_skipExisting = value;
    saveSettings();
    emit skipExistingChanged();
}

void Backend::setDecryptMode(int value)
{
    if (value < 0 || value > 1) {
        value = 0;
    }
    if (m_decryptMode == value) {
        return;
    }
    m_decryptMode = value;
    saveSettings();
    emit decryptModeChanged();
}

// ------------------------------------------------------------------ 选择文件

void Backend::addLocalFile(const QString &path)
{
    const QFileInfo info(path);
    if (!info.isFile()) {
        return;
    }
    if (!FileNaming::isSupportedFile(path)) {
        appendLog(QStringLiteral("[!] 跳过不支持的文件：%1").arg(info.fileName()));
        return;
    }
    const QString absolute = QDir::cleanPath(info.absoluteFilePath());
    for (const QString &existing : m_files) {
        if (existing.compare(absolute, Qt::CaseInsensitive) == 0) {
            return;  // 已在列表里
        }
    }
    m_files.append(absolute);
}

void Backend::addDirectory(const QString &dir)
{
    QDir directory(dir);
    if (!directory.exists()) {
        return;
    }
    QStringList filters;
    for (const QString &suffix : PlatformDecrypt::supportedSuffixes()) {
        filters.append(QStringLiteral("*.") + suffix);
    }
    const QFileInfoList entries = directory.entryInfoList(filters, QDir::Files, QDir::Name);
    int added = 0;
    for (const QFileInfo &entry : entries) {
        const int before = m_files.size();
        addLocalFile(entry.absoluteFilePath());
        if (m_files.size() > before) {
            added += 1;
        }
    }
    if (entries.isEmpty()) {
        appendLog(QStringLiteral("[!] 文件夹里没有可转换的加密音频：%1")
                      .arg(QDir::toNativeSeparators(dir)));
    } else {
        appendLog(QStringLiteral("[*] 从文件夹添加了 %1 个文件：%2")
                      .arg(added)
                      .arg(QDir::toNativeSeparators(dir)));
    }
}

void Backend::addFiles(const QVariantList &urls)
{
    const int before = m_files.size();
    for (const QVariant &item : urls) {
        const QUrl url = item.toUrl();
        if (url.isLocalFile()) {
            addLocalFile(url.toLocalFile());
        } else if (QFileInfo::exists(item.toString())) {
            addLocalFile(item.toString());
        }
    }
    if (m_files.size() != before) {
        emit filesChanged();
        setStatus(QStringLiteral("已选择 %1 个文件").arg(m_files.size()));
    }
}

void Backend::addFolder(const QUrl &url)
{
    if (!url.isLocalFile()) {
        return;
    }
    const int before = m_files.size();
    addDirectory(url.toLocalFile());
    if (m_files.size() != before) {
        emit filesChanged();
        setStatus(QStringLiteral("已选择 %1 个文件").arg(m_files.size()));
    }
}

void Backend::addUrls(const QVariantList &urls)
{
    const int before = m_files.size();
    for (const QVariant &item : urls) {
        const QUrl url = item.toUrl();
        if (!url.isLocalFile()) {
            continue;
        }
        const QFileInfo info(url.toLocalFile());
        if (info.isDir()) {
            addDirectory(info.absoluteFilePath());
        } else {
            addLocalFile(info.absoluteFilePath());
        }
    }
    if (m_files.size() != before) {
        emit filesChanged();
        setStatus(QStringLiteral("已选择 %1 个文件").arg(m_files.size()));
    }
}

void Backend::addPath(const QString &path)
{
    const QFileInfo info(path);
    if (info.isDir()) {
        addDirectory(info.absoluteFilePath());
    } else {
        addLocalFile(path);
    }
    if (!m_files.isEmpty()) {
        emit filesChanged();
        setStatus(QStringLiteral("已选择 %1 个文件").arg(m_files.size()));
    }
}

void Backend::clearFiles()
{
    if (m_files.isEmpty()) {
        return;
    }
    m_files.clear();
    emit filesChanged();
    setStatus(QStringLiteral("就绪"));
}

void Backend::setOutputDirectory(const QUrl &url)
{
    if (!url.isLocalFile()) {
        return;
    }
    setOutputDir(QDir::cleanPath(url.toLocalFile()));
}

void Backend::openOutputDir()
{
    if (m_outputDir.trimmed().isEmpty()) {
        return;
    }
    QDir().mkpath(m_outputDir);
    QDesktopServices::openUrl(QUrl::fromLocalFile(m_outputDir));
}

QString Backend::previewName(int format) const
{
    if (m_files.isEmpty()) {
        return {};
    }
    return FileNaming::targetFileName(m_files.first(), format);
}

// ------------------------------------------------------------------ 转换

void Backend::start()
{
    if (m_running) {
        return;
    }
    if (m_files.isEmpty()) {
        appendLog(QStringLiteral("[!] 还没有选择文件"));
        setStatus(QStringLiteral("请先选择文件"), true);
        return;
    }
    if (m_outputDir.trimmed().isEmpty()) {
        appendLog(QStringLiteral("[!] 还没有选择输出目录"));
        setStatus(QStringLiteral("请先选择输出目录"), true);
        return;
    }

    saveSettings();
    appendLog(QStringLiteral("──────── 开始 ────────"));
    m_cancelRequested = false;
    m_progress = 0.0;
    m_progressText.clear();
    emit progressChanged();
    setStatus(QStringLiteral("正在转换…"));
    setRunning(true);

    m_worker = new DecryptWorker(this);
    m_worker->configure(m_files, m_outputDir, m_nameFormat, m_skipExisting, m_decryptMode);
    connect(m_worker, &DecryptWorker::logMessage, this, &Backend::onWorkerLog);
    connect(m_worker, &DecryptWorker::progressChanged, this, &Backend::onWorkerProgress);
    connect(m_worker, &DecryptWorker::finished, this, &Backend::onWorkerFinished);
    connect(m_worker, &DecryptWorker::failed, this, &Backend::onWorkerFailed);
    m_worker->start();
}

void Backend::cancel()
{
    if (!m_running || m_worker == nullptr) {
        return;
    }
    m_cancelRequested = true;
    setStatus(QStringLiteral("正在停止…"));
    m_worker->cancel();
}

// ------------------------------------------------------------------ worker 回调

void Backend::onWorkerLog(const QString &line)
{
    appendLog(line);
}

void Backend::onWorkerProgress(int percent, const QString &detail, const QString &currentFile)
{
    m_progress = qBound(0.0, percent / 100.0, 1.0);
    m_progressText = detail;
    if (!currentFile.isEmpty()) {
        setStatus(QStringLiteral("转换中 · %1").arg(currentFile));
    } else {
        setStatus(detail.isEmpty() ? QStringLiteral("转换中") : detail);
    }
    emit progressChanged();
}

void Backend::onWorkerFinished(bool success, const ConvertStats &stats, const QString &summary)
{
    Q_UNUSED(stats);
    if (success) {
        m_progress = 1.0;
    }
    m_progressText = success ? QStringLiteral("转换完成")
                   : m_cancelRequested ? QStringLiteral("已停止")
                                       : QStringLiteral("完成（有失败）");
    emit progressChanged();
    appendLog(QStringLiteral("──────── 结束 ────────"));
    if (success) {
        setStatus(QStringLiteral("完成"));
    } else if (m_cancelRequested) {
        setStatus(QStringLiteral("已停止"));
    } else {
        setStatus(QStringLiteral("有文件转换失败，请查看日志"), true);
    }
    Q_UNUSED(summary);
    teardown(success);
}

void Backend::onWorkerFailed(const QString &message)
{
    appendLog(QStringLiteral("[×] %1").arg(message));
    m_progressText = QStringLiteral("失败");
    emit progressChanged();
    const QString firstLine = message.section(QLatin1Char('\n'), 0, 0).trimmed();
    setStatus(firstLine.isEmpty() ? QStringLiteral("失败") : QStringLiteral("失败：%1").arg(firstLine),
              true);
    teardown(false);
}

void Backend::teardown(bool ok)
{
    setRunning(false);
    saveSettings();
    if (m_worker != nullptr) {
        m_worker->deleteLater();
        m_worker = nullptr;
    }
    if (m_quitWhenDone) {
        const int exitCode = ok ? 0 : 1;
        QTimer::singleShot(120, qApp, [exitCode]() { QCoreApplication::exit(exitCode); });
    }
}

// ------------------------------------------------------------------ 内部

void Backend::setRunning(bool value)
{
    if (m_running == value) {
        return;
    }
    m_running = value;
    emit runningChanged();
}

void Backend::setStatus(const QString &text, bool error)
{
    const bool textChanged = m_statusText != text;
    const bool errorChanged = m_statusError != error;
    m_statusText = text;
    m_statusError = error;
    if (textChanged) {
        emit statusTextChanged();
    }
    if (errorChanged) {
        emit statusErrorChanged();
    }
}

void Backend::appendLog(const QString &line)
{
    m_logText.append(line);
    m_logText.append(QLatin1Char('\n'));
    if (m_logText.size() > kMaxLogChars) {
        m_logText = m_logText.right(kMaxLogChars / 2);
        const int newline = m_logText.indexOf(QLatin1Char('\n'));
        if (newline >= 0) {
            m_logText = m_logText.mid(newline + 1);
        }
    }
    emit logTextChanged();
    emit logWritten(line);
}

void Backend::loadSettings()
{
    QSettings settings(QString::fromLatin1(kOrganization), QString::fromLatin1(kApplication));
    // 从旧版 OpenMusicConverter 改名后，首次启动自动迁移旧设置
    if (settings.allKeys().isEmpty()) {
        QSettings oldSettings(QStringLiteral("OpenMusicConverter"),
                              QStringLiteral("OpenMusicConverter"));
        const QStringList oldKeys = oldSettings.allKeys();
        for (const QString &key : oldKeys) {
            settings.setValue(key, oldSettings.value(key));
        }
    }
    const QString fallback = defaultOutputDirectory();
    const QString saved = settings.value(QStringLiteral("outputDir"), fallback).toString().trimmed();
    // 老版本如果把默认值 <exe 目录>/output 存进了注册表，这里自动迁移到「音乐」文件夹；
    // 用户自己选过的其他目录保持不动。
    if (saved.isEmpty()
        || QDir::cleanPath(saved).compare(legacyOutputDirectory(), Qt::CaseInsensitive) == 0) {
        m_outputDir = fallback;
    } else {
        m_outputDir = QDir::cleanPath(saved);
    }
    m_nameFormat = settings.value(QStringLiteral("nameFormat"), 2).toInt();
    if (m_nameFormat < 0 || m_nameFormat > 2) {
        m_nameFormat = 2;
    }
    m_skipExisting = settings.value(QStringLiteral("skipExisting"), true).toBool();
    m_decryptMode = settings.value(QStringLiteral("decryptMode"), 0).toInt();
    if (m_decryptMode < 0 || m_decryptMode > 1) {
        m_decryptMode = 0;  // 默认：本地离线解密（不启动 QQ 音乐）
    }
}

void Backend::saveSettings() const
{
    QSettings settings(QString::fromLatin1(kOrganization), QString::fromLatin1(kApplication));
    settings.setValue(QStringLiteral("outputDir"), m_outputDir);
    settings.setValue(QStringLiteral("nameFormat"), m_nameFormat);
    settings.setValue(QStringLiteral("skipExisting"), m_skipExisting);
    settings.setValue(QStringLiteral("decryptMode"), m_decryptMode);
}