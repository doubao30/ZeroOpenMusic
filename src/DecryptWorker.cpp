#include "DecryptWorker.h"

#include "FileNaming.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QSettings>
#include <QStandardPaths>
#include <QThread>
#include <QTimer>

#include <future>

#ifdef Q_OS_WIN
#include <windows.h>
#include <tlhelp32.h>
#endif

namespace {

/// 校验输出文件头，避免把坏文件当成成功。
bool outputLooksValid(const QString &path)
{
    const QString suffix = QFileInfo(path).suffix().toLower();
    return PlatformDecrypt::looksLikeAudio(path, QStringLiteral(".") + suffix);
}

/// 启动本机安装的 QQ 音乐客户端（客户端协同模式使用）。
bool launchQQMusic(const QString &installDir, QString *error)
{
    if (installDir.isEmpty()) {
        if (error != nullptr) {
            *error = QStringLiteral("未检测到本机安装的 QQ 音乐。\n\n"
                                    "请先安装 QQ 音乐，或改用「本地离线解密」。");
        }
        return false;
    }
    const QString exe = QDir(installDir).filePath(QStringLiteral("QQMusic.exe"));
    if (!QFileInfo::exists(exe)) {
        if (error != nullptr) {
            *error = QStringLiteral("找不到 QQ 音乐主程序：%1").arg(QDir::toNativeSeparators(exe));
        }
        return false;
    }
    if (!QProcess::startDetached(exe, QStringList(), installDir)) {
        if (error != nullptr) {
            *error = QStringLiteral("无法启动 QQ 音乐客户端：%1").arg(QDir::toNativeSeparators(exe));
        }
        return false;
    }
    return true;
}

}  // namespace

DecryptWorker::DecryptWorker(QObject *parent)
    : QObject(parent)
{
}

DecryptWorker::~DecryptWorker()
{
    m_cancelled.store(true);
    if (m_nativeThread != nullptr && m_nativeThread->isRunning()) {
        m_nativeThread->wait(5000);
    }
    for (QProcess *process : m_processes) {
        process->kill();
        process->waitForFinished(2000);
    }
    m_processes.clear();
    cleanupTempDir();
}

// ------------------------------------------------------------------ 组件定位

QString DecryptWorker::hostPath()
{
    const QString candidate =
        QDir(QCoreApplication::applicationDirPath())
            .filePath(QStringLiteral("OpenQQmusic/OpenQQmusic.exe"));
    return QFileInfo::exists(candidate) ? QDir::cleanPath(candidate) : QString();
}

QString DecryptWorker::qqmusicInstallDir()
{
    const QStringList registryKeys = {
        QStringLiteral("HKEY_LOCAL_MACHINE\\SOFTWARE\\WOW6432Node\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\QQMusic"),
        QStringLiteral("HKEY_LOCAL_MACHINE\\SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\QQMusic"),
        QStringLiteral("HKEY_CURRENT_USER\\SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\QQMusic"),
    };
    for (const QString &key : registryKeys) {
        QSettings registry(key, QSettings::NativeFormat);
        const QString location = registry.value(QStringLiteral("InstallLocation")).toString().trimmed();
        if (!location.isEmpty() && QFileInfo(location).isDir()) {
            return QDir::cleanPath(location);
        }
    }
    return {};
}

bool DecryptWorker::ensureHostDlls(QString *error, bool requireClientBridge)
{
    const QString host = hostPath();
    if (host.isEmpty()) {
        if (error != nullptr) {
            *error = QStringLiteral("找不到解密组件 OpenQQmusic.exe\n\n"
                                    "请确认程序目录下存在 OpenQQmusic 文件夹（里面应有 OpenQQmusic.exe）。");
        }
        return false;
    }

    const QString hostDir = QFileInfo(host).absolutePath();
    const QStringList required = {
        QStringLiteral("QQMusicCommon.dll"),
        QStringLiteral("CommonFunction.dll"),
        QStringLiteral("VMProtectSDK32.dll"),
    };

    QStringList missing;
    for (const QString &name : required) {
        if (!QFileInfo::exists(QDir(hostDir).filePath(name))) {
            missing.append(name);
        }
    }
    if (!missing.isEmpty()) {
        // 缺少的 DLL 尝试从本机 QQ 音乐安装目录复制（这些 DLL 由 QQ 音乐自带）
        const QString qqDir = qqmusicInstallDir();
        if (!qqDir.isEmpty()) {
            for (const QString &name : missing) {
                const QString from = QDir(qqDir).filePath(name);
                const QString to = QDir(hostDir).filePath(name);
                if (QFileInfo::exists(from)) {
                    QFile::copy(from, to);
                }
            }
        }

        QStringList stillMissing;
        for (const QString &name : missing) {
            if (!QFileInfo::exists(QDir(hostDir).filePath(name))) {
                stillMissing.append(name);
            }
        }
        if (!stillMissing.isEmpty()) {
            if (error != nullptr) {
                *error = QStringLiteral("缺少解密组件：%1\n\n"
                                        "请先安装 QQ 音乐，或把这些 DLL 放到 %2。")
                             .arg(stillMissing.join(QStringLiteral("、")),
                                  QDir::toNativeSeparators(hostDir));
            }
            return false;
        }
    }

    if (requireClientBridge) {
        const QString bridge = QDir(hostDir).filePath(QStringLiteral("omc_client.dll"));
        if (!QFileInfo::exists(bridge)) {
            if (error != nullptr) {
                *error = QStringLiteral("缺少客户端协同解密模块 omc_client.dll\n\n"
                                        "请确认程序目录完整（OpenQQmusic 文件夹内应包含 omc_client.dll），"
                                        "或改用「本地离线解密」。");
            }
            return false;
        }
    }
    return true;
}

bool DecryptWorker::findQQMusicProcess(quint32 *pid, bool *hasWindow)
{
#ifdef Q_OS_WIN
    bool foundAny = false;
    bool foundWindow = false;
    quint32 firstPid = 0;
    quint32 windowPid = 0;

    struct Search {
        DWORD pid;
        int found;
    };

    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot != INVALID_HANDLE_VALUE) {
        PROCESSENTRY32W entry;
        ZeroMemory(&entry, sizeof(entry));
        entry.dwSize = sizeof(entry);
        if (Process32FirstW(snapshot, &entry)) {
            do {
                if (_wcsicmp(entry.szExeFile, L"QQMusic.exe") != 0) {
                    continue;
                }
                if (!foundAny) {
                    foundAny = true;
                    firstPid = entry.th32ProcessID;
                }
                Search search{entry.th32ProcessID, 0};
                EnumWindows(
                    [](HWND hwnd, LPARAM lp) -> BOOL {
                        Search *s = reinterpret_cast<Search *>(lp);
                        DWORD owner = 0;
                        GetWindowThreadProcessId(hwnd, &owner);
                        if (owner == s->pid && IsWindowVisible(hwnd)) {
                            s->found = 1;
                            return FALSE;
                        }
                        return TRUE;
                    },
                    reinterpret_cast<LPARAM>(&search));
                if (search.found) {
                    foundWindow = true;
                    windowPid = entry.th32ProcessID;
                    break;
                }
            } while (Process32NextW(snapshot, &entry));
        }
        CloseHandle(snapshot);
    }

    if (pid != nullptr) {
        *pid = foundWindow ? windowPid : firstPid;
    }
    if (hasWindow != nullptr) {
        *hasWindow = foundWindow;
    }
    return foundAny;
#else
    if (pid != nullptr) {
        *pid = 0;
    }
    if (hasWindow != nullptr) {
        *hasWindow = false;
    }
    return false;
#endif
}

// ------------------------------------------------------------------ key 库（可选）

QStringList DecryptWorker::musicexNames(const QString &path)
{
    // 尾块布局：[176 字节元数据][16 字节尾：size|ver|"musicex\0"]
    static constexpr int kStructSize = 0xB0;
    static constexpr int kTrailerSize = 16;
    static const QByteArray kMagic("musicex\0", 8);

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    const qint64 total = file.size();
    if (total < kStructSize + kTrailerSize) {
        return {};
    }
    if (!file.seek(total - (kStructSize + kTrailerSize))) {
        return {};
    }
    const QByteArray blob = file.read(kStructSize + kTrailerSize);
    if (blob.size() < kStructSize + kTrailerSize || !blob.endsWith(kMagic)) {
        return {};
    }

    QStringList names;
    QString current;
    for (int offset = 12; offset + 1 < kStructSize - 4; offset += 2) {
        const ushort code = static_cast<ushort>(static_cast<uchar>(blob.at(offset)))
                            | (static_cast<ushort>(static_cast<uchar>(blob.at(offset + 1))) << 8);
        if (code >= 32 && code < 0x7F) {
            current.append(QChar(code));
        } else {
            if (current.size() >= 3) {
                names.append(current);
            }
            current.clear();
        }
    }
    if (current.size() >= 3) {
        names.append(current);
    }
    return names;
}

void DecryptWorker::loadKeyStore()
{
    m_keys.clear();

    const QString appDir = QCoreApplication::applicationDirPath();
    const QStringList candidates = {
        QDir(appDir).filePath(QStringLiteral("keys.json")),
        QDir(appDir).filePath(QStringLiteral("OpenQQmusic/keys.json")),
        QDir(appDir).filePath(QStringLiteral("../keys.json")),
        QDir::current().filePath(QStringLiteral("keys.json")),
    };

    for (const QString &path : candidates) {
        if (!QFileInfo::exists(path)) {
            continue;
        }
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) {
            continue;
        }
        QJsonParseError parseError{};
        const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
        if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
            continue;
        }
        const QJsonObject object = document.object();
        for (auto it = object.begin(); it != object.end(); ++it) {
            const QString value = it.value().toString();
            if (!value.isEmpty()) {
                m_keys.insert(it.key(), value);
            }
        }
        emit logMessage(QStringLiteral("[*] key 库：%1（%2 条）")
                            .arg(QDir::toNativeSeparators(path))
                            .arg(m_keys.size()));
        return;
    }
    // 找不到 keys.json 不提示：QQ 音乐 v19.x 的多数文件可以直接解密
}

QString DecryptWorker::keyForFile(const QString &path) const
{
    if (m_keys.isEmpty()) {
        return {};
    }
    const QStringList names = musicexNames(path);
    for (const QString &name : names) {
        const auto it = m_keys.constFind(name);
        if (it != m_keys.constEnd()) {
            return it.value();
        }
    }
    const QFileInfo info(path);
    for (const QString &key : {info.fileName(), info.completeBaseName(), info.baseName()}) {
        const auto it = m_keys.constFind(key);
        if (it != m_keys.constEnd()) {
            return it.value();
        }
    }
    return {};
}

// ------------------------------------------------------------------ 提示文案

QString DecryptWorker::fatalText(const QString &code)
{
    if (code == QLatin1String("NO_QQMUSIC")) {
        return QStringLiteral("未检测到正在运行的 QQ 音乐客户端");
    }
    if (code == QLatin1String("ACCESS_DENIED")) {
        return QStringLiteral("无法访问 QQ 音乐进程：请尝试以管理员身份运行本程序，"
                              "或退出以管理员身份运行的 QQ 音乐后重试");
    }
    if (code == QLatin1String("OPEN_PROCESS_FAILED")) {
        return QStringLiteral("无法打开 QQ 音乐进程");
    }
    if (code == QLatin1String("NOT_32BIT")) {
        return QStringLiteral("当前 QQ 音乐客户端不是 32 位版本，客户端协同解密暂不支持");
    }
    if (code == QLatin1String("MISSING_CLIENT_MODULE")) {
        return QStringLiteral("缺少客户端协同解密模块 omc_client.dll，请重新解压完整程序包");
    }
    if (code == QLatin1String("INJECT_FAILED")) {
        return QStringLiteral("无法在 QQ 音乐客户端中加载解密模块（可能被安全软件拦截，可尝试以管理员身份运行）");
    }
    if (code == QLatin1String("MODULE_TIMEOUT")) {
        return QStringLiteral("客户端解密模块启动超时（可能被安全软件拦截）");
    }
    if (code == QLatin1String("CLIENT_EXITED")) {
        return QStringLiteral("QQ 音乐客户端已退出，转换中断");
    }
    if (code == QLatin1String("CLIENT_TIMEOUT")) {
        return QStringLiteral("QQ 音乐客户端超过 120 秒无响应，转换超时");
    }
    if (code == QLatin1String("NO_RESULTS") || code == QLatin1String("PREPARE_FAILED")
        || code == QLatin1String("PREPARE_DIR") || code == QLatin1String("PREPARE_JOBS")
        || code == QLatin1String("PREPARE_COPY_DLL")) {
        return QStringLiteral("客户端协同解密未能获取结果（请检查临时目录是否可写）");
    }
    if (code == QLatin1String("NO_DECODER_DLL")) {
        return QStringLiteral("QQ 音乐客户端中未找到解码组件 QQMusicCommon.dll");
    }
    if (code == QLatin1String("EXPORT_MISMATCH")) {
        return QStringLiteral("QQMusicCommon.dll 版本不匹配：缺少所需解密接口");
    }
    if (code == QLatin1String("OUT_OF_MEMORY")) {
        return QStringLiteral("QQ 音乐客户端内存不足");
    }
    if (code == QLatin1String("NO_JOB_LIST")) {
        return QStringLiteral("无法读取任务列表");
    }
    return code.isEmpty() ? QStringLiteral("客户端协同解密发生未知错误") : code;
}

QString DecryptWorker::failReason(const QString &raw)
{
    if (raw == QLatin1String("open")) {
        return QStringLiteral("打开失败（文件损坏、格式不支持或缺少对应密钥）");
    }
    if (raw == QLatin1String("empty")) {
        return QStringLiteral("文件内容为空");
    }
    if (raw.startsWith(QLatin1String("create:"))) {
        return QStringLiteral("无法创建输出文件（系统错误码 %1）").arg(raw.mid(7));
    }
    if (raw.startsWith(QLatin1String("rc="))) {
        return QStringLiteral("读取解密数据失败（错误码 %1）").arg(raw.mid(3));
    }
    return raw;
}

// ------------------------------------------------------------------ 主流程

void DecryptWorker::configure(const QStringList &files, const QString &outputDir, int nameFormat,
                              bool skipExisting, int decryptMode)
{
    m_files = files;
    m_outputDir = outputDir;
    m_nameFormat = nameFormat;
    m_skipExisting = skipExisting;
    m_decryptMode = decryptMode == ClientAssisted ? ClientAssisted : LocalOffline;
}

int DecryptWorker::progressPercent() const
{
    if (m_total <= 0) {
        return 0;
    }
    return qBound(0, m_done * 100 / m_total, 100);
}

QString DecryptWorker::progressDetail() const
{
    return QStringLiteral("已处理 %1/%2").arg(m_done).arg(m_total);
}

void DecryptWorker::cleanupTempDir()
{
    if (m_tempDir.isEmpty()) {
        return;
    }
    QDir dir(m_tempDir);
    if (dir.exists()) {
        dir.removeRecursively();
    }
    m_tempDir.clear();
}

void DecryptWorker::start()
{
    m_stats = ConvertStats();
    m_done = 0;
    m_total = 0;
    m_pending = 0;
    m_cancelled.store(false);
    m_fatalError.clear();
    m_waitingClient = false;
    m_pendingJobs.clear();
    m_qqJobs.clear();
    m_nativeJobs.clear();
    m_nativeRunning = false;
    m_nativeThread = nullptr;
    cleanupTempDir();

    if (m_files.isEmpty()) {
        emit failed(QStringLiteral("还没有选择要转换的文件"));
        return;
    }
    m_outputDir = QFileInfo(m_outputDir).absoluteFilePath();
    if (!QDir().mkpath(m_outputDir)) {
        emit failed(QStringLiteral("无法创建输出目录：%1").arg(QDir::toNativeSeparators(m_outputDir)));
        return;
    }
    emit logMessage(QStringLiteral("[*] 输出目录：%1").arg(QDir::toNativeSeparators(m_outputDir)));
    loadKeyStore();

    m_total = m_files.size();
    QSet<QString> usedTargets;

    for (const QString &sourcePath : m_files) {
        const QFileInfo info(sourcePath);
        const auto kind = PlatformDecrypt::kindForPath(sourcePath);
        if (kind == PlatformDecrypt::Kind::Unsupported) {
            m_stats.failed += 1;
            m_done += 1;
            emit logMessage(QStringLiteral("[×] 不支持的格式：%1").arg(info.fileName()));
            continue;
        }

        QString extension;
        if (kind == PlatformDecrypt::Kind::QQ) {
            extension = FileNaming::extensionFor(sourcePath);
        } else {
            // 酷狗 / 网易云 / 酷我 / 喜马拉雅的文件头里不直接写输出后缀，
            // 先解密前几百字节探测出真正的音频格式（flac/mp3/ogg/m4a/wav）。
            extension = PlatformDecrypt::probeExtension(sourcePath);
            if (extension.isEmpty()) {
                extension = FileNaming::extensionFor(sourcePath);  // 损坏文件也给默认后缀，解密时报具体错误
            }
        }
        if (extension.isEmpty()) {
            m_stats.failed += 1;
            m_done += 1;
            emit logMessage(QStringLiteral("[×] 不支持的格式：%1").arg(info.fileName()));
            continue;
        }

        // QQ 音乐是「歌名 - 歌手」，酷狗 / 网易云 / 酷我 / 喜马拉雅常见为「歌手 - 歌名」
        const bool artistFirst = kind != PlatformDecrypt::Kind::QQ;
        const QString base = FileNaming::formatStem(info.completeBaseName(), m_nameFormat, artistFirst);
        QString targetName = base + extension;
        QString targetKey = targetName.toLower();
        for (int index = 2; usedTargets.contains(targetKey); ++index) {
            targetName = QStringLiteral("%1 (%2)%3").arg(base).arg(index).arg(extension);
            targetKey = targetName.toLower();
        }
        usedTargets.insert(targetKey);

        const QString target = QDir::cleanPath(QDir(m_outputDir).filePath(targetName));
        if (m_skipExisting && QFileInfo::exists(target)) {
            m_stats.skipped += 1;
            m_done += 1;
            emit logMessage(QStringLiteral("[*] 已存在，跳过：%1").arg(targetName));
            continue;
        }

        if (kind == PlatformDecrypt::Kind::QQ) {
            const QString key = keyForFile(info.absoluteFilePath());
            m_qqJobs.append(QStringLiteral("%1\t%2\t%3")
                                .arg(QDir::toNativeSeparators(info.absoluteFilePath()), target, key));
        } else {
            NativeJob job;
            job.source = info.absoluteFilePath();
            job.target = target;
            job.kind = kind;
            m_nativeJobs.append(job);
        }
    }

    emit progressChanged(progressPercent(), progressDetail(), QString());

    if (m_qqJobs.isEmpty() && m_nativeJobs.isEmpty()) {
        finishConversion();
        return;
    }

    const bool clientMode = m_decryptMode == ClientAssisted;

    // 只有存在 QQ 音乐文件时才需要 QQ 音乐解码组件；其他平台纯内置离线解密
    if (!m_qqJobs.isEmpty()) {
        QString dllError;
        if (!ensureHostDlls(&dllError, clientMode)) {
            emit failed(dllError);
            return;
        }
        emit logMessage(clientMode
                            ? QStringLiteral("[*] QQ 音乐解密方式：客户端协同解密（需运行 QQ 音乐）")
                            : QStringLiteral("[*] QQ 音乐解密方式：本地离线解密（无需 QQ 音乐）"));
    }
    if (!m_nativeJobs.isEmpty()) {
        emit logMessage(QStringLiteral("[*] 其他平台（酷狗 / 网易云 / 酷我 / 喜马拉雅）：使用内置离线解密"));
    }

    emit logMessage(QStringLiteral("[*] 开始转换 %1 个文件")
                        .arg(m_qqJobs.size() + m_nativeJobs.size()));

    if (!m_nativeJobs.isEmpty()) {
        startNativePhase();
    } else {
        startQqPhase();
    }
}

void DecryptWorker::startNativePhase()
{
    m_nativeRunning = true;
    const QVector<NativeJob> jobs = m_nativeJobs;
    QThread *thread = QThread::create([this, jobs]() {
        for (const NativeJob &job : jobs) {
            if (m_cancelled.load()) {
                break;
            }
            QElapsedTimer timer;
            timer.start();
            qint64 bytes = 0;
            QString error;
            bool ok = PlatformDecrypt::decrypt(job.source, job.target, job.kind, m_cancelled, &bytes,
                                               &error);
            const qint64 elapsed = timer.elapsed();
            if (m_cancelled.load()) {
                break;
            }
            if (ok && !outputLooksValid(job.target)) {
                QFile::remove(job.target);
                ok = false;
                bytes = 0;
                error = QStringLiteral("输出文件校验失败（文件头不正确）");
            }
            QMetaObject::invokeMethod(
                this,
                [this, job, ok, bytes, elapsed, error]() {
                    handleNativeResult(job, ok, bytes, elapsed, error);
                },
                Qt::QueuedConnection);
        }
        QMetaObject::invokeMethod(this, [this]() { nativePhaseDone(); }, Qt::QueuedConnection);
    });
    m_nativeThread = thread;
    connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    thread->start();
}

void DecryptWorker::handleNativeResult(const NativeJob &job, bool ok, qint64 bytes,
                                       qint64 elapsedMs, const QString &error)
{
    const QString sourceName = QFileInfo(job.source).fileName();
    const QString targetName = QFileInfo(job.target).fileName();
    if (ok) {
        m_stats.decrypted += 1;
        m_stats.bytes += bytes;
        m_done += 1;
        emit logMessage(QStringLiteral("[√] %1 → %2（%3 MB，%4s）")
                            .arg(sourceName,
                                 targetName,
                                 QString::number(bytes / 1024.0 / 1024.0, 'f', 1),
                                 QString::number(elapsedMs / 1000.0, 'f', 1)));
    } else {
        m_stats.failed += 1;
        m_done += 1;
        const QString reason = error.isEmpty() ? QStringLiteral("转换失败") : error;
        emit logMessage(QStringLiteral("[×] %1：%2").arg(sourceName, reason));
    }
    emit progressChanged(progressPercent(), progressDetail(), sourceName);
}

void DecryptWorker::nativePhaseDone()
{
    m_nativeRunning = false;
    m_nativeThread = nullptr;
    if (m_cancelled.load()) {
        finishConversion();
        return;
    }
    startQqPhase();
}

void DecryptWorker::startQqPhase()
{
    if (m_cancelled.load() || m_qqJobs.isEmpty()) {
        finishConversion();
        return;
    }

    const bool clientMode = m_decryptMode == ClientAssisted;
    if (clientMode) {
        quint32 pid = 0;
        bool hasWindow = false;
        if (!findQQMusicProcess(&pid, &hasWindow)) {
            QString launchError;
            if (!launchQQMusic(qqmusicInstallDir(), &launchError)) {
                emit failed(launchError);
                return;
            }
            emit logMessage(QStringLiteral("[*] 未检测到运行中的 QQ 音乐，正在启动客户端…"));
            m_waitingClient = true;
            m_clientStable = false;
            m_pendingJobs = m_qqJobs;
            m_clientWaitTimer.start();
            m_clientStableTimer.invalidate();
            waitForClientThenLaunch(m_qqJobs);
            return;
        }
        emit logMessage(QStringLiteral("[*] 已连接运行中的 QQ 音乐客户端（PID %1）").arg(pid));
    }

    launchShards(m_qqJobs);
}

void DecryptWorker::finishConversion()
{
    const QString summary = QStringLiteral("成功 %1 · 跳过 %2 · 失败 %3")
                                .arg(m_stats.decrypted)
                                .arg(m_stats.skipped)
                                .arg(m_stats.failed);
    emit logMessage(QStringLiteral("[*] %1").arg(summary));
    emit finished(!m_cancelled.load() && m_stats.failed == 0, m_stats, summary);
}

void DecryptWorker::waitForClientThenLaunch(const QStringList &jobs)
{
    if (m_cancelled.load() || !m_waitingClient) {
        return;
    }

    quint32 pid = 0;
    bool hasWindow = false;
    const bool running = findQQMusicProcess(&pid, &hasWindow);
    const qint64 waited = m_clientWaitTimer.elapsed();

    if (!running && waited >= 20000) {
        m_waitingClient = false;
        m_pendingJobs.clear();
        emit failed(QStringLiteral("QQ 音乐启动超时，请手动打开并登录 QQ 音乐后重试"));
        return;
    }

    if (running && (hasWindow || waited >= 20000)) {
        if (!m_clientStable) {
            m_clientStable = true;
            m_clientStableTimer.start();
        } else if (m_clientStableTimer.elapsed() >= 1200) {
            m_waitingClient = false;
            m_pendingJobs.clear();
            emit logMessage(QStringLiteral("[*] QQ 音乐客户端已就绪（PID %1）").arg(pid));
            emit logMessage(QStringLiteral("[*] 开始转换 %1 个 QQ 音乐文件").arg(jobs.size()));
            launchShards(jobs);
            return;
        }
    } else if (waited >= 20000) {
        m_waitingClient = false;
        m_pendingJobs.clear();
        emit failed(QStringLiteral("QQ 音乐启动超时，请手动打开并登录 QQ 音乐后重试"));
        return;
    }

    QTimer::singleShot(200, this, [this, jobs]() { waitForClientThenLaunch(jobs); });
}

void DecryptWorker::launchShards(const QStringList &jobs)
{
    const QString host = hostPath();
    const bool clientMode = m_decryptMode == ClientAssisted;

    // 临时目录只放任务列表：系统 TEMP → 输出目录 → exe 目录
    const QString suffix = QString::number(QCoreApplication::applicationPid());
    QStringList candidates;
    const QString tempRoot = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
    if (!tempRoot.isEmpty()) {
        candidates << QDir(tempRoot).filePath(QStringLiteral("ZeroOpenMusic_%1").arg(suffix));
    }
    candidates << QDir(m_outputDir).filePath(QStringLiteral(".omc_tmp_%1").arg(suffix));
    candidates << QDir(QCoreApplication::applicationDirPath())
                      .filePath(QStringLiteral("omc_tmp_%1").arg(suffix));

    for (const QString &candidate : candidates) {
        if (QDir().mkpath(candidate)) {
            m_tempDir = candidate;
            break;
        }
    }
    if (m_tempDir.isEmpty()) {
        emit failed(QStringLiteral("无法创建临时目录"));
        return;
    }

    // 客户端协同模式统一只开 1 个会话（与官方客户端共用进程，串行更稳）；本地离线按 CPU 并行
    const int cores = QThread::idealThreadCount();
    const int workers = clientMode ? 1 : qBound(1, qMin(cores > 0 ? cores : 4, 16), jobs.size());
    QVector<QStringList> shards(workers);
    for (int index = 0; index < jobs.size(); ++index) {
        shards[index % workers].append(jobs.at(index));
    }

    for (int shardIndex = 0; shardIndex < workers; ++shardIndex) {
        const QStringList shard = shards.at(shardIndex);
        const QString listPath =
            QDir(m_tempDir).filePath(QStringLiteral("jobs_%1.txt").arg(shardIndex));
        QFile listFile(listPath);
        if (!listFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            emit failed(QStringLiteral("写不了任务列表：%1").arg(QDir::toNativeSeparators(listPath)));
            return;
        }
        QVector<QPair<QString, QString>> mapping;
        for (const QString &job : shard) {
            const QStringList parts = job.split(QLatin1Char('\t'));
            mapping.append(qMakePair(parts.value(0), parts.value(1)));
            listFile.write((job + QStringLiteral("\n")).toUtf8());
        }
        listFile.close();

        auto *process = new QProcess(this);
        process->setProcessChannelMode(QProcess::MergedChannels);
        m_shards.insert(process, mapping);

        connect(process, &QProcess::readyReadStandardOutput, this, [this, process]() {
            const QString chunk = QString::fromLocal8Bit(process->readAllStandardOutput());
            const QStringList lines = chunk.split(QLatin1Char('\n'));
            for (const QString &line : lines) {
                const QString trimmed = line.trimmed();
                if (!trimmed.isEmpty()) {
                    handleLine(process, trimmed);
                }
            }
        });
        connect(process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
                [this, process](int, QProcess::ExitStatus status) {
                    // 收尾前把管道里剩下的输出读完
                    const QString rest = QString::fromLocal8Bit(process->readAllStandardOutput());
                    for (const QString &line : rest.split(QLatin1Char('\n'))) {
                        const QString trimmed = line.trimmed();
                        if (!trimmed.isEmpty()) {
                            handleLine(process, trimmed);
                        }
                    }
                    closeProcess(process, status == QProcess::CrashExit);
                });

        m_processes.append(process);
        m_pending += 1;
        QStringList args;
        if (clientMode) {
            args << QStringLiteral("--client");
        }
        args << (QStringLiteral("@") + listPath);
        process->start(host, args);
        if (!process->waitForStarted(8000)) {
            m_pending -= 1;
            m_processes.removeAll(process);
            m_shards.remove(process);
            process->deleteLater();
            emit failed(QStringLiteral("OpenQQmusic 启动失败：%1").arg(process->errorString()));
            return;
        }
    }
}

void DecryptWorker::handleLine(QProcess *process, const QString &line)
{
    const QStringList parts = line.split(QLatin1Char('\t'));
    const QString kind = parts.value(0);
    if (kind == QLatin1String("FATAL")) {
        m_fatalError = fatalText(parts.value(1).trimmed());
        return;
    }
    if (kind != QLatin1String("OK") && kind != QLatin1String("FAIL")) {
        return;  // DONE / CANCELLED 等忽略
    }

    const int jobId = parts.value(1).toInt();
    const QVector<QPair<QString, QString>> mapping = m_shards.value(process);
    const QString source = (jobId >= 0 && jobId < mapping.size()) ? mapping.at(jobId).first : QString();
    const QString target = (jobId >= 0 && jobId < mapping.size()) ? mapping.at(jobId).second : QString();
    const QString sourceName = QFileInfo(source).fileName();
    const QString targetName = QFileInfo(target).fileName();

    if (kind == QLatin1String("OK")) {
        const qint64 bytes = parts.value(2).toLongLong();
        if (!outputLooksValid(target)) {
            QFile::remove(target);
            m_stats.failed += 1;
            m_done += 1;
            emit logMessage(QStringLiteral("[×] %1：输出文件校验失败（缺少 ekey 或格式不支持）")
                                .arg(targetName));
        } else {
            const qint64 elapsed = parts.value(6).toLongLong();
            m_stats.decrypted += 1;
            m_stats.bytes += bytes;
            m_done += 1;
            emit logMessage(QStringLiteral("[√] %1 → %2（%3 MB，%4s）")
                                .arg(sourceName,
                                     targetName,
                                     QString::number(bytes / 1024.0 / 1024.0, 'f', 1),
                                     QString::number(elapsed / 1000.0, 'f', 1)));
        }
    } else {
        m_stats.failed += 1;
        m_done += 1;
        emit logMessage(QStringLiteral("[×] %1：%2").arg(sourceName, failReason(parts.value(2))));
    }
    emit progressChanged(progressPercent(), progressDetail(), sourceName);
}

void DecryptWorker::closeProcess(QProcess *process, bool crashed)
{
    if (!m_processes.contains(process)) {
        return;
    }
    m_processes.removeAll(process);
    m_shards.remove(process);
    m_pending -= 1;
    if (crashed && !m_cancelled.load()) {
        emit logMessage(QStringLiteral("[!] OpenQQmusic 进程异常退出"));
    }
    process->deleteLater();

    if (m_pending > 0) {
        return;
    }

    cleanupTempDir();

    if (!m_fatalError.isEmpty() && m_done == 0) {
        emit failed(m_fatalError);
        return;
    }
    if (!m_fatalError.isEmpty()) {
        emit logMessage(QStringLiteral("[!] %1").arg(m_fatalError));
    }

    finishConversion();
}

void DecryptWorker::cancel()
{
    m_cancelled.store(true);
    if (m_waitingClient) {
        m_waitingClient = false;
        m_pendingJobs.clear();
        emit logMessage(QStringLiteral("[!] 已停止"));
        finishConversion();
        return;
    }
    if (m_nativeRunning) {
        emit logMessage(QStringLiteral("[!] 正在停止…"));
        return;  // 后台线程在下一个 1 MB 分块处退出，然后 nativePhaseDone 会收尾
    }
    if (!m_processes.isEmpty()) {
        emit logMessage(QStringLiteral("[!] 正在停止…"));
        const QList<QProcess *> processes = m_processes;
        for (QProcess *process : processes) {
            process->kill();
        }
    }
}