#pragma once

#include <QObject>
#include <QString>
#include <QUrl>
#include <QList>
#include <QStringList>

class QNetworkAccessManager;
class QNetworkReply;
class QFile;

/// 启动时同时访问 GitHub 与 Gitee 的 Release 接口检查新版本。
/// 发现新版本后把版本号、更新内容暴露给 QML，用户确认后优先从 Gitee 下载更新包，
/// Gitee 不可用时自动回退 GitHub。
/// 便携版：下载便携版 zip 到软件当前所在文件夹，命名为「Zero Open Music_版本号.zip」。
class UpdateChecker : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString currentVersion READ currentVersion CONSTANT)
    Q_PROPERTY(bool portable READ portable CONSTANT)
    Q_PROPERTY(bool checking READ checking NOTIFY stateChanged)
    Q_PROPERTY(bool updateAvailable READ updateAvailable NOTIFY updateChanged)
    Q_PROPERTY(QString latestVersion READ latestVersion NOTIFY updateChanged)
    Q_PROPERTY(QString releaseTitle READ releaseTitle NOTIFY updateChanged)
    Q_PROPERTY(QString releaseNotes READ releaseNotes NOTIFY updateChanged)
    Q_PROPERTY(QString checkMessage READ checkMessage NOTIFY stateChanged)
    Q_PROPERTY(bool downloading READ downloading NOTIFY downloadChanged)
    Q_PROPERTY(bool downloadFinished READ downloadFinished NOTIFY downloadChanged)
    Q_PROPERTY(double downloadProgress READ downloadProgress NOTIFY downloadChanged)
    Q_PROPERTY(QString downloadText READ downloadText NOTIFY downloadChanged)
    Q_PROPERTY(QString downloadPath READ downloadPath NOTIFY downloadChanged)
    Q_PROPERTY(bool downloadError READ downloadError NOTIFY downloadChanged)
    Q_PROPERTY(QString downloadUrl READ downloadUrl NOTIFY updateChanged)

public:
    explicit UpdateChecker(QObject *parent = nullptr);
    ~UpdateChecker() override;

    QString currentVersion() const;
    bool portable() const;
    bool checking() const { return m_checking; }
    bool updateAvailable() const { return m_updateAvailable; }
    QString latestVersion() const { return m_latestVersion; }
    QString releaseTitle() const { return m_releaseTitle; }
    QString releaseNotes() const { return m_releaseNotes; }
    QString checkMessage() const { return m_checkMessage; }
    bool downloading() const { return m_downloading; }
    bool downloadFinished() const { return m_downloadFinished; }
    double downloadProgress() const { return m_downloadProgress; }
    QString downloadText() const { return m_downloadText; }
    QString downloadPath() const { return m_downloadPath; }
    bool downloadError() const { return m_downloadError; }
    QString downloadUrl() const { return m_downloadUrl; }

    Q_INVOKABLE void checkForUpdates();
    Q_INVOKABLE void downloadAndInstall();
    Q_INVOKABLE void openReleasePage();
    Q_INVOKABLE void openDownloadFolder();

signals:
    void stateChanged();
    void updateChanged();
    void downloadChanged();
    void updateFound(const QString &version, const QString &notes);

private slots:
    void onReplyFinished(QNetworkReply *reply);

private:
    struct ReleaseInfo {
        bool valid = false;
        QString source;
        QString version;
        QString title;
        QString notes;
        QString pageUrl;
        QString setupUrl;
        QString portableUrl;
    };

    void fetchRelease(const QUrl &url, const QString &source);
    void finishCheck();
    void startDownloadAttempt();
    ReleaseInfo parseRelease(const QByteArray &data, const QString &source) const;
    static QString normalizeVersion(QString version);
    static bool versionGreater(const QString &a, const QString &b);
    static QString plainNotes(const QString &markdown);
    static QUrl latestReleaseUrl(bool gitee);

    QNetworkAccessManager *m_manager = nullptr;
    QList<QNetworkReply *> m_pendingReplies;
    QList<ReleaseInfo> m_results;
    bool m_checking = false;
    bool m_updateAvailable = false;
    QString m_latestVersion;
    QString m_releaseTitle;
    QString m_releaseNotes;
    QString m_releasePageUrl;
    QString m_downloadUrl;
    QStringList m_downloadUrls;
    QString m_downloadSourceLabel;
    QString m_checkMessage;

    QNetworkReply *m_downloadReply = nullptr;
    QFile *m_downloadFile = nullptr;
    QString m_downloadPath;
    int m_downloadIndex = 0;
    bool m_downloading = false;
    bool m_downloadFinished = false;
    bool m_downloadError = false;
    double m_downloadProgress = 0.0;
    QString m_downloadText;
};
