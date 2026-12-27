#include "Backend.h"
#include "UpdateChecker.h"

#include <QColor>
#include <QCommandLineParser>
#include <QFile>
#include <QFont>
#include <QGuiApplication>
#include <QIcon>
#include <QPalette>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QStyleHints>
#include <QTimer>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace {

/// 让高分屏（如 200% 缩放）下界面清晰，不被系统放大糊掉。
void enableHighDpiAwareness()
{
#ifdef Q_OS_WIN
    using SetContextFn = BOOL(WINAPI *)(void *);
    const HMODULE user32 = GetModuleHandleW(L"user32.dll");
    if (user32 != nullptr) {
        auto setContext = reinterpret_cast<SetContextFn>(
            GetProcAddress(user32, "SetProcessDpiAwarenessContext"));
        if (setContext != nullptr) {
            setContext(reinterpret_cast<void *>(-4));  // PER_MONITOR_AWARE_V2
            return;
        }
        using SetAwarenessFn = BOOL(WINAPI *)();
        auto setAwareness = reinterpret_cast<SetAwarenessFn>(
            GetProcAddress(user32, "SetProcessDPIAware"));
        if (setAwareness != nullptr) {
            setAwareness();
        }
    }
#endif
}

/// 纯黑白配色，完全跟随系统深浅色（不使用任何彩色）。
void applyMonochromePalette()
{
    const bool dark = QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Dark;

    QPalette p;
    if (dark) {
        p.setColor(QPalette::Window, QColor(0x12, 0x12, 0x12));
        p.setColor(QPalette::WindowText, QColor(0xF0, 0xF0, 0xF0));
        p.setColor(QPalette::Base, QColor(0x1A, 0x1A, 0x1A));
        p.setColor(QPalette::AlternateBase, QColor(0x20, 0x20, 0x20));
        p.setColor(QPalette::Text, QColor(0xF0, 0xF0, 0xF0));
        p.setColor(QPalette::Button, QColor(0x24, 0x24, 0x24));
        p.setColor(QPalette::ButtonText, QColor(0xF0, 0xF0, 0xF0));
        p.setColor(QPalette::BrightText, Qt::white);
        p.setColor(QPalette::Highlight, QColor(0xE8, 0xE8, 0xE8));
        p.setColor(QPalette::HighlightedText, QColor(0x11, 0x11, 0x11));
        p.setColor(QPalette::Mid, QColor(0x3C, 0x3C, 0x3C));
        p.setColor(QPalette::Dark, QColor(0x50, 0x50, 0x50));
        p.setColor(QPalette::Light, QColor(0x2A, 0x2A, 0x2A));
        p.setColor(QPalette::Shadow, Qt::black);
        p.setColor(QPalette::ToolTipBase, QColor(0x24, 0x24, 0x24));
        p.setColor(QPalette::ToolTipText, QColor(0xF0, 0xF0, 0xF0));
        p.setColor(QPalette::PlaceholderText, QColor(0x8C, 0x8C, 0x8C));
        p.setColor(QPalette::Link, QColor(0xF0, 0xF0, 0xF0));
        p.setColor(QPalette::LinkVisited, QColor(0xC8, 0xC8, 0xC8));
        p.setColor(QPalette::Disabled, QPalette::Text, QColor(0x6E, 0x6E, 0x6E));
        p.setColor(QPalette::Disabled, QPalette::ButtonText, QColor(0x6E, 0x6E, 0x6E));
        p.setColor(QPalette::Disabled, QPalette::WindowText, QColor(0x6E, 0x6E, 0x6E));
    } else {
        p.setColor(QPalette::Window, Qt::white);
        p.setColor(QPalette::WindowText, QColor(0x11, 0x11, 0x11));
        p.setColor(QPalette::Base, QColor(0xFA, 0xFA, 0xFA));
        p.setColor(QPalette::AlternateBase, QColor(0xF2, 0xF2, 0xF2));
        p.setColor(QPalette::Text, QColor(0x11, 0x11, 0x11));
        p.setColor(QPalette::Button, QColor(0xF0, 0xF0, 0xF0));
        p.setColor(QPalette::ButtonText, QColor(0x11, 0x11, 0x11));
        p.setColor(QPalette::BrightText, Qt::white);
        p.setColor(QPalette::Highlight, QColor(0x11, 0x11, 0x11));
        p.setColor(QPalette::HighlightedText, Qt::white);
        p.setColor(QPalette::Mid, QColor(0xD4, 0xD4, 0xD4));
        p.setColor(QPalette::Dark, QColor(0xB0, 0xB0, 0xB0));
        p.setColor(QPalette::Light, Qt::white);
        p.setColor(QPalette::Shadow, QColor(0x88, 0x88, 0x88));
        p.setColor(QPalette::ToolTipBase, Qt::white);
        p.setColor(QPalette::ToolTipText, QColor(0x11, 0x11, 0x11));
        p.setColor(QPalette::PlaceholderText, QColor(0x88, 0x88, 0x88));
        p.setColor(QPalette::Link, QColor(0x11, 0x11, 0x11));
        p.setColor(QPalette::LinkVisited, QColor(0x44, 0x44, 0x44));
        p.setColor(QPalette::Disabled, QPalette::Text, QColor(0x9A, 0x9A, 0x9A));
        p.setColor(QPalette::Disabled, QPalette::ButtonText, QColor(0x9A, 0x9A, 0x9A));
        p.setColor(QPalette::Disabled, QPalette::WindowText, QColor(0x9A, 0x9A, 0x9A));
    }
    QGuiApplication::setPalette(p);
}

}  // namespace

int main(int argc, char *argv[])
{
    enableHighDpiAwareness();
    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName(QStringLiteral("ZeroOpenMusic"));
    QGuiApplication::setApplicationVersion(QStringLiteral(APP_VERSION));
    QGuiApplication::setOrganizationName(QStringLiteral("ZeroOpenMusic"));
    QGuiApplication::setWindowIcon(QIcon(QStringLiteral(":/assets/app.ico")));

    QQuickStyle::setStyle(QStringLiteral("Fusion"));

    QFont font{QStringLiteral("Microsoft YaHei UI")};
    font.setPointSize(10);
    QGuiApplication::setFont(font);

    applyMonochromePalette();
    QObject::connect(app.styleHints(), &QStyleHints::colorSchemeChanged, &app,
                     [](Qt::ColorScheme) { applyMonochromePalette(); });

    // ---------------------------------------------------------- 命令行
    QCommandLineParser parser;
    parser.setApplicationDescription(
        QStringLiteral("Zero Open Music：把 QQ 音乐 / 酷狗 / 网易云 / 酷我 / 喜马拉雅等加密音频转为通用格式"));
    parser.addHelpOption();
    parser.addVersionOption();
    const QCommandLineOption srcOption(
        {QStringLiteral("s"), QStringLiteral("src")},
        QStringLiteral("要转换的文件或文件夹，可重复指定"), QStringLiteral("path"));
    const QCommandLineOption outOption(
        {QStringLiteral("o"), QStringLiteral("output")},
        QStringLiteral("输出目录"), QStringLiteral("dir"));
    const QCommandLineOption formatOption(
        {QStringLiteral("f"), QStringLiteral("format")},
        QStringLiteral("文件名格式：0=歌词+歌曲(按歌手+歌名), 1=歌手+歌名, 2=歌名+歌手"),
        QStringLiteral("n"));
    const QCommandLineOption autoOption(
        {QStringLiteral("a"), QStringLiteral("auto")},
        QStringLiteral("选好文件后立即开始转换"));
    const QCommandLineOption modeOption(
        {QStringLiteral("m"), QStringLiteral("mode")},
        QStringLiteral("QQ 音乐解密方式：0=本地离线解密（默认，无需 QQ 音乐），1=客户端协同解密（需运行 QQ 音乐）；其他平台使用内置离线解密"),
        QStringLiteral("n"));
    const QCommandLineOption quitOption(
        QStringLiteral("quit-when-done"),
        QStringLiteral("转换结束后退出程序（退出码 0 成功 / 1 失败）"));
    const QCommandLineOption logOption(
        QStringLiteral("log-file"), QStringLiteral("把日志追加写入该文件"), QStringLiteral("file"));
    parser.addOption(srcOption);
    parser.addOption(outOption);
    parser.addOption(formatOption);
    parser.addOption(autoOption);
    parser.addOption(modeOption);
    parser.addOption(quitOption);
    parser.addOption(logOption);
    parser.process(app);

    Backend backend;
    UpdateChecker updater;
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("backend"), &backend);
    engine.rootContext()->setContextProperty(QStringLiteral("updater"), &updater);

    const QString logFile = parser.value(logOption);
    if (!logFile.isEmpty()) {
        QObject::connect(&backend, &Backend::logWritten, &backend,
                         [logFile](const QString &line) {
                             QFile file(logFile);
                             if (file.open(QIODevice::Append | QIODevice::Text)) {
                                 file.write(line.toUtf8());
                                 file.write("\n");
                             }
                         });
    }

    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    if (engine.rootObjects().isEmpty()) {
        return 1;
    }

    // 每次启动自动同时访问 GitHub 与 Gitee 仓库检查新版本
    if (!parser.isSet(QStringLiteral("help")) && !parser.isSet(QStringLiteral("version"))) {
        QTimer::singleShot(1200, &updater, &UpdateChecker::checkForUpdates);
    }

    const QStringList sources = parser.values(srcOption);
    for (const QString &source : sources) {
        backend.addPath(source);
    }
    if (parser.isSet(outOption)) {
        backend.setOutputDir(parser.value(outOption));
    }
    if (parser.isSet(formatOption)) {
        backend.setNameFormat(parser.value(formatOption).toInt());
    }
    if (parser.isSet(modeOption)) {
        backend.setDecryptMode(parser.value(modeOption).toInt());
    }
    backend.setQuitWhenDone(parser.isSet(quitOption));
    if (!sources.isEmpty() && (parser.isSet(autoOption) || parser.isSet(quitOption))) {
        QTimer::singleShot(0, &backend, &Backend::start);
    }

    return app.exec();
}