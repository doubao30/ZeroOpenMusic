#pragma once

#include "DecryptWorker.h"

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>

/// 给 QML 界面用的后端：管理已选文件、输出目录、设置项，并驱动 DecryptWorker。
/// 只保留「加密音频 → 通用音频」的转换功能：没有封面 / 歌词 / MV / 刮削 / 播放器。
class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString appVersion READ appVersion CONSTANT)
    Q_PROPERTY(bool darkMode READ darkMode NOTIFY darkModeChanged)
    Q_PROPERTY(QStringList files READ files NOTIFY filesChanged)
    Q_PROPERTY(QString outputDir READ outputDir WRITE setOutputDir NOTIFY outputDirChanged)
    Q_PROPERTY(int nameFormat READ nameFormat WRITE setNameFormat NOTIFY nameFormatChanged)
    Q_PROPERTY(bool skipExisting READ skipExisting WRITE setSkipExisting NOTIFY skipExistingChanged)
    Q_PROPERTY(int decryptMode READ decryptMode WRITE setDecryptMode NOTIFY decryptModeChanged)
    Q_PROPERTY(bool running READ running NOTIFY runningChanged)
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(QString progressText READ progressText NOTIFY progressChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY statusTextChanged)
    Q_PROPERTY(bool statusError READ statusError NOTIFY statusErrorChanged)
    Q_PROPERTY(QString logText READ logText NOTIFY logTextChanged)

public:
    explicit Backend(QObject *parent = nullptr);
    ~Backend() override;

    QString appVersion() const;
    bool darkMode() const;

    QStringList files() const { return m_files; }
    QString outputDir() const { return m_outputDir; }
    void setOutputDir(const QString &value);
    int nameFormat() const { return m_nameFormat; }
    void setNameFormat(int value);
    bool skipExisting() const { return m_skipExisting; }
    void setSkipExisting(bool value);
    int decryptMode() const { return m_decryptMode; }
    void setDecryptMode(int value);
    bool running() const { return m_running; }
    double progress() const { return m_progress; }
    QString progressText() const { return m_progressText; }
    QString statusText() const { return m_statusText; }
    bool statusError() const { return m_statusError; }
    QString logText() const { return m_logText; }

    void setQuitWhenDone(bool value) { m_quitWhenDone = value; }

    // ---- QML 可调用的操作 ----
    Q_INVOKABLE void addFiles(const QVariantList &urls);
    Q_INVOKABLE void addFolder(const QUrl &url);
    Q_INVOKABLE void addUrls(const QVariantList &urls);  // 拖拽：文件或文件夹都行
    Q_INVOKABLE void addPath(const QString &path);       // 命令行用
    Q_INVOKABLE void clearFiles();
    Q_INVOKABLE void setOutputDirectory(const QUrl &url);
    Q_INVOKABLE void openOutputDir();
    Q_INVOKABLE QString previewName(int format) const;

public slots:
    void start();
    void cancel();

signals:
    void darkModeChanged();
    void filesChanged();
    void outputDirChanged();
    void nameFormatChanged();
    void skipExistingChanged();
    void decryptModeChanged();
    void runningChanged();
    void progressChanged();
    void statusTextChanged();
    void statusErrorChanged();
    void logTextChanged();
    void logWritten(const QString &line);

private slots:
    void onWorkerLog(const QString &line);
    void onWorkerProgress(int percent, const QString &detail, const QString &currentFile);
    void onWorkerFinished(bool success, const ConvertStats &stats, const QString &summary);
    void onWorkerFailed(const QString &message);

private:
    void loadSettings();
    void saveSettings() const;
    void appendLog(const QString &line);
    void setStatus(const QString &text, bool error = false);
    void setRunning(bool value);
    void addLocalFile(const QString &path);
    void addDirectory(const QString &dir);
    void teardown(bool ok);

    QStringList m_files;
    QString m_outputDir;
    int m_nameFormat = 2;
    bool m_skipExisting = true;
    int m_decryptMode = 0;  // 0=本地离线解密（默认），1=客户端协同解密（需运行 QQ 音乐）

    bool m_running = false;
    bool m_cancelRequested = false;
    bool m_quitWhenDone = false;
    double m_progress = 0.0;
    QString m_progressText;
    QString m_statusText;
    bool m_statusError = false;
    QString m_logText;

    DecryptWorker *m_worker = nullptr;
};