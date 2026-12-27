import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs

ApplicationWindow {
    id: win

    width: 900
    height: 740
    minimumWidth: 720
    minimumHeight: 600
    visible: true
    title: "Zero Open Music v" + backend.appVersion
    color: bg
    font.pixelSize: 13

    // 纯黑白，跟随系统深浅色（不使用任何彩色）
    readonly property bool dark: backend.darkMode
    readonly property color bg: dark ? "#121212" : "#ffffff"
    readonly property color fg: dark ? "#f0f0f0" : "#111111"
    readonly property color fgDim: dark ? "#9c9c9c" : "#666666"
    readonly property color borderCol: dark ? "#3c3c3c" : "#d4d4d4"
    readonly property color fieldBg: dark ? "#1a1a1a" : "#fafafa"
    readonly property color subtle: dark ? "#181818" : "#f6f6f6"
    readonly property color accent: dark ? "#e8e8e8" : "#111111"
    readonly property color accentText: dark ? "#111111" : "#ffffff"
    readonly property color errorCol: dark ? "#ff6b6b" : "#c62828"
    readonly property string sampleName: backend.files.length > 0
                                           ? backend.previewName(backend.nameFormat) : ""
    property string promptedUpdateVersion: ""

    Pane {
        anchors.fill: parent
        padding: 18

        background: Rectangle {
            color: win.bg
        }

        // 让所有 Fusion 控件（按钮、单选框、复选框、进度条等）都变成黑白
        palette {
            window: win.bg
            windowText: win.fg
            base: win.fieldBg
            alternateBase: win.bg
            text: win.fg
            button: win.dark ? "#242424" : "#f0f0f0"
            buttonText: win.fg
            brightText: win.dark ? "#ffffff" : "#ffffff"
            highlight: win.accent
            highlightedText: win.accentText
            mid: win.borderCol
            dark: win.borderCol
            light: win.bg
            shadow: win.dark ? "#000000" : "#888888"
            placeholderText: win.fgDim
        }

        ColumnLayout {
            anchors.fill: parent
            spacing: 12

            // 顶栏：标题 + 版本 + 设置
            RowLayout {
                Layout.fillWidth: true
                spacing: 10
                Image {
                    source: "qrc:/assets/zero_logo.png"
                    Layout.preferredWidth: 40
                    Layout.preferredHeight: 40
                    fillMode: Image.PreserveAspectFit
                    smooth: true
                    sourceSize.width: 80
                    sourceSize.height: 80
                }
                Text {
                    text: "Zero Open Music"
                    color: win.fg
                    font.pixelSize: 20
                    font.weight: Font.DemiBold
                }
                Text {
                    text: "v" + backend.appVersion
                    color: win.fgDim
                    font.pixelSize: 12
                    Layout.alignment: Qt.AlignBottom
                    Layout.bottomMargin: 2
                }
                Item { Layout.fillWidth: true }
                Button {
                    text: "设置"
                    onClicked: settingsDialog.open()
                }
            }

            // 选择文件
            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Button { text: "选择文件"; onClicked: fileDialog.open() }
                Button { text: "选择文件夹"; onClicked: folderDialog.open() }
                Button {
                    text: "清空"
                    enabled: backend.files.length > 0
                    onClicked: backend.clearFiles()
                }
                // 专门提示：紧跟在“清空”按钮后面，长期显示
                Rectangle {
                    id: topHintBox
                    Layout.fillWidth: true
                    Layout.minimumWidth: 240
                    Layout.preferredHeight: topHintText.implicitHeight + 12
                    color: win.subtle
                    border.width: 1
                    border.color: win.fg
                    radius: 4

                    Text {
                        id: topHintText
                        x: 8
                        y: 6
                        width: parent.width - 16
                        text: "提示：如果 QQ 音乐转换失败，可能是因为下载的音质是臻品全景声或臻品母带，改为 SQ 无损或 Hi-Res 无损等普通音质就可以解决；其他音乐平台也一样。"
                        color: win.fg
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                        wrapMode: Text.Wrap
                    }
                }
                Text {
                    text: "已选 " + backend.files.length + " 个文件"
                    color: win.fgDim
                    Layout.alignment: Qt.AlignVCenter
                }
            }

            // 文件列表（支持拖放）
            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumHeight: 180
                color: win.fieldBg
                border.width: windowDrop.containsDrag ? 2 : 1
                border.color: windowDrop.containsDrag ? win.accent : win.borderCol
                radius: 4

                ListView {
                    id: fileView
                    anchors.fill: parent
                    anchors.margins: 4
                    clip: true
                    model: backend.files
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
                    delegate: Text {
                        required property string modelData
                        width: ListView.view.width
                        text: modelData
                        color: win.fg
                        elide: Text.ElideMiddle
                        topPadding: 3
                        bottomPadding: 3
                        leftPadding: 4
                        rightPadding: 4
                    }
                }

                Text {
                    anchors.centerIn: parent
                    width: parent.width - 48
                    visible: backend.files.length === 0
                    text: windowDrop.containsDrag
                          ? "松开鼠标即可添加文件"
                          : "尚未选择文件\n\n点击上方「选择文件」或「选择文件夹」\n也可以把 .mflac / .mgg / .kgm / .ncm 等加密音频直接拖到这里"
                    color: windowDrop.containsDrag ? win.fg : win.fgDim
                    horizontalAlignment: Text.AlignHCenter
                    lineHeight: 1.15
                }
            }

            // 输出目录
            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Text {
                    text: "输出目录"
                    color: win.fgDim
                    Layout.preferredWidth: 56
                }
                TextField {
                    Layout.fillWidth: true
                    text: backend.outputDir
                    readOnly: true
                    selectByMouse: true
                }
                Button { text: "选择…"; onClicked: outputDialog.open() }
                Button { text: "打开"; onClicked: backend.openOutputDir() }
            }

            // 开始 / 停止 / 进度
            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Button {
                    id: startButton
                    text: backend.running ? "转换中…" : "开始转换"
                    enabled: !backend.running && backend.files.length > 0
                    Layout.preferredWidth: 108
                    Layout.preferredHeight: 30
                    onClicked: backend.start()

                    // 唯一的“主按钮”：黑底白字 / 白底黑字，其余按钮都是普通灰
                    background: Rectangle {
                        radius: 3
                        color: !startButton.enabled
                               ? (win.dark ? "#1f1f1f" : "#efefef")
                               : startButton.down
                                 ? (win.dark ? "#c8c8c8" : "#333333")
                                 : win.accent
                        border.width: 1
                        border.color: startButton.enabled ? win.accent : win.borderCol
                    }
                    contentItem: Text {
                        text: startButton.text
                        color: startButton.enabled ? win.accentText : win.fgDim
                        font: startButton.font
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                }
                Button {
                    text: "停止"
                    enabled: backend.running
                    Layout.preferredWidth: 72
                    onClicked: backend.cancel()
                }
                ProgressBar {
                    Layout.fillWidth: true
                    from: 0
                    to: 1
                    value: backend.progress
                }
                Text {
                    text: backend.progressText
                    color: win.fgDim
                    Layout.preferredWidth: 120
                    horizontalAlignment: Text.AlignRight
                    elide: Text.ElideRight
                }
            }

            // 状态（出错时变红并加粗，便于一眼看到失败原因）
            Text {
                Layout.fillWidth: true
                text: backend.statusText
                color: backend.statusError ? win.errorCol : win.fg
                font.weight: backend.statusError ? Font.DemiBold : Font.Normal
                elide: Text.ElideRight
            }

            // 日志输出栏：顶部固定显示醒目提示，下方滚动显示日志
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 170
                Layout.minimumHeight: 120
                color: win.subtle
                border.width: 1
                border.color: win.borderCol
                radius: 4

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 1
                    spacing: 0

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: bottomHintText.implicitHeight + 12
                        color: win.bg
                        radius: 3

                        Text {
                            id: bottomHintText
                            x: 8
                            y: 6
                            width: parent.width - 16
                            text: "提示：如果 QQ 音乐转换失败，可能是因为下载的音质是臻品全景声或臻品母带，改为 SQ 无损或 Hi-Res 无损等普通音质就可以解决；其他音乐平台也一样。"
                            color: win.fg
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                            wrapMode: Text.Wrap
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 1
                        color: win.borderCol
                    }

                    ScrollView {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        ScrollBar.vertical.policy: ScrollBar.AsNeeded

                        TextArea {
                            id: logArea
                            readOnly: true
                            text: backend.logText
                            font.family: "Consolas"
                            font.pixelSize: 12
                            color: win.fgDim
                            wrapMode: TextEdit.Wrap
                            selectByMouse: true
                            background: Rectangle { color: "transparent" }
                        }
                    }
                }
            }
        }

        // 整个窗口都支持拖入文件 / 文件夹；拖到文件框时框会高亮
        DropArea {
            id: windowDrop
            anchors.fill: parent
            onEntered: function(drag) {
                if (drag.hasUrls) {
                    drag.accept(Qt.CopyAction)
                }
            }
            onDropped: function(drop) {
                if (drop.hasUrls) {
                    backend.addUrls(drop.urls)
                    drop.accept(Qt.CopyAction)
                }
            }
        }
    }

    Connections {
        target: backend
        function onLogTextChanged() {
            logArea.cursorPosition = logArea.length
        }
    }

    Connections {
        target: updater
        function onUpdateAvailableChanged() {
            if (updater.updateAvailable && updater.latestVersion !== win.promptedUpdateVersion) {
                win.promptedUpdateVersion = updater.latestVersion
                updateDialog.open()
            }
        }
    }

    FileDialog {
        id: fileDialog
        title: "选择加密音乐文件"
        fileMode: FileDialog.OpenFiles
        nameFilters: ["加密音频 (*.mflac *.mflac0 *.mgg *.mgg1 *.kgm *.kgma *.vpr *.ncm *.kwm *.xm)", "所有文件 (*)"]
        onAccepted: backend.addFiles(selectedFiles)
    }

    FolderDialog {
        id: folderDialog
        title: "选择包含加密音乐的文件夹"
        onAccepted: backend.addFolder(selectedFolder)
    }

    FolderDialog {
        id: outputDialog
        title: "选择输出目录"
        onAccepted: backend.setOutputDirectory(selectedFolder)
    }

    Dialog {
        id: settingsDialog
        title: "设置"
        modal: true
        anchors.centerIn: Overlay.overlay
        width: 520
        closePolicy: Popup.CloseOnEscape
        property int currentPage: 0
        onAboutToShow: currentPage = 0

        palette {
            window: win.bg
            windowText: win.fg
            base: win.fieldBg
            alternateBase: win.bg
            text: win.fg
            button: win.dark ? "#242424" : "#f0f0f0"
            buttonText: win.fg
            highlight: win.accent
            highlightedText: win.accentText
            mid: win.borderCol
            dark: win.borderCol
            light: win.bg
            placeholderText: win.fgDim
        }

        contentItem: ColumnLayout {
            spacing: 10

            // 选项页切换：设置 / 帮助
            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Button {
                    id: settingsPageButton
                    text: "设置"
                    Layout.preferredWidth: 88
                    Layout.preferredHeight: 30
                    onClicked: settingsDialog.currentPage = 0
                    background: Rectangle {
                        radius: 3
                        color: settingsDialog.currentPage === 0 ? win.accent : win.subtle
                        border.width: 1
                        border.color: settingsDialog.currentPage === 0 ? win.accent : win.borderCol
                    }
                    contentItem: Text {
                        text: settingsPageButton.text
                        color: settingsDialog.currentPage === 0 ? win.accentText : win.fg
                        font.pixelSize: 13
                        font.weight: settingsDialog.currentPage === 0 ? Font.DemiBold : Font.Normal
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                }

                Button {
                    id: helpPageButton
                    text: "帮助"
                    Layout.preferredWidth: 88
                    Layout.preferredHeight: 30
                    onClicked: settingsDialog.currentPage = 1
                    background: Rectangle {
                        radius: 3
                        color: settingsDialog.currentPage === 1 ? win.accent : win.subtle
                        border.width: 1
                        border.color: settingsDialog.currentPage === 1 ? win.accent : win.borderCol
                    }
                    contentItem: Text {
                        text: helpPageButton.text
                        color: settingsDialog.currentPage === 1 ? win.accentText : win.fg
                        font.pixelSize: 13
                        font.weight: settingsDialog.currentPage === 1 ? Font.DemiBold : Font.Normal
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                }

                Item { Layout.fillWidth: true }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: win.borderCol
            }

            // 设置页
            ColumnLayout {
                visible: settingsDialog.currentPage === 0
                Layout.fillWidth: true
                spacing: 6

            // 单选组 1：解密方式（独立父容器，避免和文件名格式的单选按钮互斥）
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6

            Text {
                text: "解密方式"
                color: win.fg
                font.weight: Font.DemiBold
            }
            RadioButton {
                id: modeLocal
                text: "本地离线解密（Local Offline，默认）"
                checked: backend.decryptMode === 0
                onClicked: backend.decryptMode = 0
            }
            Text {
                Layout.fillWidth: true
                Layout.leftMargin: 28
                Layout.rightMargin: 4
                text: "独立调用本机 QQ 音乐的解码组件完成转换，无需启动客户端，速度快、资源占用低，适用于绝大多数加密音频。"
                color: win.fgDim
                font.pixelSize: 12
                wrapMode: Text.Wrap
            }
            RadioButton {
                id: modeClient
                text: "客户端协同解密（Client-Assisted，需运行 QQ 音乐）"
                checked: backend.decryptMode === 1
                onClicked: backend.decryptMode = 1
            }
            Text {
                Layout.fillWidth: true
                Layout.leftMargin: 28
                Layout.rightMargin: 4
                text: "由运行中的 QQ 音乐客户端在进程内完成转换，可复用客户端会话中的密钥，适合离线模式提示缺少密钥的文件；使用时会自动启动并连接 QQ 音乐，请保持客户端已登录。"
                color: win.fgDim
                font.pixelSize: 12
                wrapMode: Text.Wrap
            }
            Text {
                Layout.fillWidth: true
                Layout.leftMargin: 28
                Layout.rightMargin: 4
                Layout.topMargin: 2
                text: "以上两种方式仅用于 QQ 音乐文件；酷狗、网易云、酷我、喜马拉雅等格式使用内置离线解密，无需启动任何客户端。切换后从下一次转换起生效。"
                color: win.fgDim
                font.pixelSize: 12
                wrapMode: Text.Wrap
            }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.topMargin: 4
                Layout.bottomMargin: 2
                Layout.preferredHeight: 1
                color: win.borderCol
            }

            // 单选组 2：文件名格式（独立父容器，和上面的解密方式互不影响）
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6

            Text {
                text: "文件名格式"
                color: win.fg
                font.weight: Font.DemiBold
            }
            RadioButton {
                text: "歌词+歌曲"
                checked: backend.nameFormat === 0
                onClicked: backend.nameFormat = 0
            }
            RadioButton {
                text: "歌手+歌名"
                checked: backend.nameFormat === 1
                onClicked: backend.nameFormat = 1
            }
            RadioButton {
                text: "歌名+歌手"
                checked: backend.nameFormat === 2
                onClicked: backend.nameFormat = 2
            }
            }

            CheckBox {
                text: "跳过已存在的文件"
                checked: backend.skipExisting
                onClicked: backend.skipExisting = checked
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.topMargin: 4
                Layout.preferredHeight: 1
                color: win.borderCol
            }

            // 下载音质提示
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: hintText.implicitHeight + 18
                color: win.subtle
                border.width: 1
                border.color: win.borderCol
                radius: 4

                Text {
                    id: hintText
                    x: 9
                    y: 8
                    width: parent.width - 18
                    text: "如果 QQ 音乐转换失败，可能是因为下载的音质是臻品全景声或臻品母带，改为 SQ 无损或 Hi-Res 无损等普通音质就可以解决；其他音乐平台也一样。"
                    color: win.fg
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }
            }

            Text {
                Layout.fillWidth: true
                text: win.sampleName.length > 0
                      ? "命名示例：" + win.sampleName
                      : "命名示例：选好文件后这里会显示预览"
                color: win.fgDim
                font.pixelSize: 12
                wrapMode: Text.WrapAnywhere
            }
            Text {
                Layout.fillWidth: true
                text: "支持格式：QQ 音乐 .mflac / .mflac0 / .mgg / .mgg1；酷狗 .kgm / .kgma / .vpr；网易云 .ncm；酷我 .kwm；喜马拉雅/虾米 .xm"
                color: win.fgDim
                font.pixelSize: 12
                wrapMode: Text.Wrap
            }
            Text {
                Layout.fillWidth: true
                text: "本软件只保留格式转换功能，不下载封面、歌词、MV。"
                color: win.fgDim
                font.pixelSize: 12
                wrapMode: Text.Wrap
            }

            } // 设置页结束

            // 帮助选项页
            ColumnLayout {
                visible: settingsDialog.currentPage === 1
                Layout.fillWidth: true
                spacing: 10

                Text {
                    text: "帮助"
                    color: win.fg
                    font.pixelSize: 15
                    font.weight: Font.DemiBold
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 64
                    color: win.subtle
                    border.width: 1
                    border.color: win.borderCol
                    radius: 4

                    TextEdit {
                        id: contactText
                        anchors.verticalCenter: parent.verticalCenter
                        x: 16
                        width: parent.width - 32
                        text: "有问题请联系邮箱：z18126222832@icloud.com"
                        readOnly: true
                        selectByMouse: true
                        color: win.fg
                        font.pixelSize: 15
                        font.weight: Font.DemiBold
                        horizontalAlignment: TextEdit.AlignHCenter
                        wrapMode: TextEdit.Wrap
                    }
                }

                Text {
                    Layout.fillWidth: true
                    text: "如遇到转换失败或其他问题，请通过邮箱联系 Zero Open Music 作者；联系时请说明具体问题，方便定位和修复。"
                    color: win.fgDim
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Button {
                        text: updater.checking ? "检查中…" : "检查更新"
                        enabled: !updater.checking
                        onClicked: updater.checkForUpdates()
                    }
                    Text {
                        Layout.fillWidth: true
                        text: updater.checkMessage
                        color: win.fgDim
                        font.pixelSize: 12
                        wrapMode: Text.Wrap
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: 2
                Item { Layout.fillWidth: true }
                Button {
                    text: "确定"
                    Layout.preferredWidth: 80
                    onClicked: settingsDialog.close()
                }
            }
        }
    }

    Dialog {
        id: updateDialog
        title: updater.latestVersion.length > 0
               ? ("发现新版本 v" + updater.latestVersion)
               : "发现新版本"
        modal: true
        anchors.centerIn: Overlay.overlay
        width: 560
        closePolicy: Popup.CloseOnEscape

        palette {
            window: win.bg
            windowText: win.fg
            base: win.fieldBg
            alternateBase: win.bg
            text: win.fg
            button: win.dark ? "#242424" : "#f0f0f0"
            buttonText: win.fg
            highlight: win.accent
            highlightedText: win.accentText
            mid: win.borderCol
            dark: win.borderCol
            light: win.bg
            placeholderText: win.fgDim
        }

        contentItem: ColumnLayout {
            spacing: 10

            Text {
                text: "Zero Open Music 有新版本可用"
                color: win.fg
                font.pixelSize: 16
                font.weight: Font.DemiBold
            }

            Text {
                Layout.fillWidth: true
                text: "当前版本 v" + updater.currentVersion
                      + "  →  最新版本 v" + updater.latestVersion
                color: win.fgDim
                font.pixelSize: 12
            }

            Text {
                text: "更新内容"
                color: win.fg
                font.pixelSize: 13
                font.weight: Font.DemiBold
                Layout.topMargin: 2
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 240
                color: win.subtle
                border.width: 1
                border.color: win.borderCol
                radius: 4

                ScrollView {
                    anchors.fill: parent
                    anchors.margins: 4
                    clip: true

                    TextArea {
                        id: updateNotesArea
                        text: updater.releaseNotes
                        readOnly: true
                        selectByMouse: true
                        wrapMode: TextEdit.Wrap
                        color: win.fg
                        font.pixelSize: 13
                        background: Rectangle { color: "transparent" }
                    }
                }
            }

            Text {
                visible: updater.portable
                Layout.fillWidth: true
                text: "便携版更新包会下载到当前软件所在的文件夹，文件名：Zero Open Music_" + updater.latestVersion + ".zip"
                color: win.fgDim
                font.pixelSize: 12
                wrapMode: Text.Wrap
            }

            Text {
                visible: updater.downloadText.length > 0
                Layout.fillWidth: true
                text: updater.downloadText
                color: updater.downloadError ? win.errorCol : win.fgDim
                font.pixelSize: 12
                wrapMode: Text.Wrap
            }

            ProgressBar {
                visible: updater.downloading
                Layout.fillWidth: true
                from: 0
                to: 1
                value: updater.downloadProgress >= 0 ? updater.downloadProgress : 0
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: 2
                spacing: 8
                Button {
                    visible: updater.downloadError
                    text: "打开下载页"
                    onClicked: updater.openReleasePage()
                }
                Button {
                    visible: updater.downloadFinished
                    text: "打开文件夹"
                    onClicked: updater.openDownloadFolder()
                }
                Item { Layout.fillWidth: true }
                Button {
                    text: "稍后"
                    enabled: !updater.downloading
                    Layout.preferredWidth: 80
                    onClicked: updateDialog.close()
                }
                Button {
                    text: updater.downloading ? "下载中…"
                          : (updater.downloadFinished ? "已下载"
                             : (updater.downloadError ? "重试下载" : "立即更新"))
                    enabled: !updater.downloading && !updater.downloadFinished
                    Layout.preferredWidth: 100
                    onClicked: updater.downloadAndInstall()
                }
            }
        }
    }
}
