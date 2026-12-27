#pragma once

#include "PlatformDecrypt.h"

#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QString>
#include <QStringList>
#include <QVector>

#include <atomic>

class QThread;

/// 一次转换任务的统计。
struct ConvertStats {
    int decrypted = 0;
    int skipped = 0;
    int failed = 0;
    qint64 bytes = 0;
};

/// 解密方式（针对 QQ 音乐文件；其他平台使用内置离线解密）。
///   LocalOffline   —— 本地离线解密：32 位宿主自行加载 QQMusicCommon.dll 直接解密，无需 QQ 音乐运行（默认）。
///   ClientAssisted —— 客户端协同解密：把桥接模块注入运行中的 QQ 音乐客户端，在其进程内解密。
enum DecryptMode {
    LocalOffline = 0,
    ClientAssisted = 1,
};

/// 只做一件事：把选中的加密音频解密成通用格式。
/// 支持 QQ 音乐 .mflac/.mflac0/.mgg/.mgg1（两种解密方式），以及
/// 酷狗 .kgm/.kgma/.vpr、网易云 .ncm、酷我 .kwm、喜马拉雅/虾米 .xm（内置离线解密）。
/// 不联网、不附封面歌词。
class DecryptWorker : public QObject {
    Q_OBJECT

public:
    explicit DecryptWorker(QObject *parent = nullptr);
    ~DecryptWorker() override;

    void configure(const QStringList &files, const QString &outputDir, int nameFormat,
                   bool skipExisting, int decryptMode = LocalOffline);

    /// <exe 目录>/OpenQQmusic/OpenQQmusic.exe
    static QString hostPath();
    /// 确保 QQMusicCommon.dll 等解密组件就在宿主旁边；缺了会尝试从 QQ 音乐安装目录复制。
    /// requireClientBridge 为 true 时同时检查客户端桥接模块 omc_client.dll。
    static bool ensureHostDlls(QString *error = nullptr, bool requireClientBridge = false);
    /// 本机 QQ 音乐安装目录（注册表 InstallLocation），找不到返回空。
    static QString qqmusicInstallDir();

public slots:
    void start();
    void cancel();

signals:
    void logMessage(const QString &line);
    void progressChanged(int percent, const QString &detail, const QString &currentFile);
    void finished(bool success, const ConvertStats &stats, const QString &summary);
    void failed(const QString &message);

private:
    struct NativeJob {
        QString source;
        QString target;
        PlatformDecrypt::Kind kind = PlatformDecrypt::Kind::Unsupported;
    };

    void loadKeyStore();
    QString keyForFile(const QString &path) const;
    void launchShards(const QStringList &jobs);
    void handleLine(QProcess *process, const QString &line);
    void closeProcess(QProcess *process, bool crashed);
    void cleanupTempDir();
    void waitForClientThenLaunch(const QStringList &jobs);
    void startNativePhase();
    void nativePhaseDone();
    void startQqPhase();
    void handleNativeResult(const NativeJob &job, bool ok, qint64 bytes, qint64 elapsedMs,
                            const QString &error);
    void finishConversion();
    static QStringList musicexNames(const QString &path);
    static QString fatalText(const QString &code);
    static QString failReason(const QString &raw);
    static bool findQQMusicProcess(quint32 *pid = nullptr, bool *hasWindow = nullptr);
    int progressPercent() const;
    QString progressDetail() const;

    QStringList m_files;
    QString m_outputDir;
    int m_nameFormat = 2;
    bool m_skipExisting = true;
    int m_decryptMode = LocalOffline;

    QHash<QString, QString> m_keys;
    QList<QProcess *> m_processes;
    QHash<QProcess *, QVector<QPair<QString, QString>>> m_shards;
    QString m_tempDir;
    int m_pending = 0;

    // 客户端协同模式：等待 QQ 音乐进程/窗口就绪后继续发起转换
    bool m_waitingClient = false;
    bool m_clientStable = false;
    QElapsedTimer m_clientWaitTimer;
    QElapsedTimer m_clientStableTimer;
    QStringList m_pendingJobs;

    // 多平台：先跑内置离线任务（后台线程），完成后再跑 QQ 音乐任务
    QVector<NativeJob> m_nativeJobs;
    QStringList m_qqJobs;
    QPointer<QThread> m_nativeThread;
    bool m_nativeRunning = false;

    int m_total = 0;
    int m_done = 0;
    std::atomic_bool m_cancelled{false};
    QString m_fatalError;
    ConvertStats m_stats;
};