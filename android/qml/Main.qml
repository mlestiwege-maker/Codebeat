import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

ApplicationWindow {
    id: window
    width: 420
    height: 780
    visible: true
    title: "Codebeat"
    color: "#06090f"

    readonly property color bg: "#06090f"
    readonly property color panel: "#0d1420"
    property color accent: "#22d3ee"
    property int accentIdx: 0
    readonly property var accentColors: ["#22d3ee", "#a78bfa", "#f472b6", "#34d399", "#fbbf24"]
    readonly property var accentNames: ["Cyan", "Purple", "Pink", "Green", "Amber"]

    property string pinEntry: ""
    property bool pinPadVisible: false
    property var waveHeights: []
    property var netHistory: []

    function cycleAccent() {
        accentIdx = (accentIdx + 1) % accentColors.length;
        accent = accentColors[accentIdx];
    }
    function colorizeCode(code) {
        var esc = function (s) {
            return s.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;");
        };
        var kw = /\b(include|return|int|void|float|double|bool|char|class|struct|for|while|if|else|public|private|def|import|from|function|const|let|var|new|auto|template|namespace|using|try|catch|throw|fn|pub|mut|impl|async|await|print|echo)\b/g;
        var lines = code.split("\n");
        var out = [];
        for (var i = 0; i < lines.length; ++i) {
            var line = lines[i];
            var comment = "";
            var ci = line.indexOf("//");
            if (ci >= 0) {
                comment = line.substring(ci);
                line = line.substring(0, ci);
            }
            var s = esc(line);
            s = s.replace(/("[^"]*"|'[^']*')/g, '<span style="color:#fb923c">$1</span>');
            s = s.replace(kw, '<span style="color:#f472b6">$1</span>');
            if (comment)
                s += '<span style="color:#64748b">' + esc(comment) + '</span>';
            out.push(s);
        }
        return out.join("<br/>");
    }

    // --- Stack navigation: settings(1) -> home(2) -> list(3) -> chat(4);
    //     sections (voice/terminal/system/models/projects/viewer) sit above home.
    function currentName() {
        return stack.currentItem ? stack.currentItem.objectName : "";
    }
    function popTo(level) {
        while (stack.depth > level)
            stack.pop();
    }
    function gotoSettings() { popTo(1); }
    function gotoHome() {
        popTo(2);
        if (currentName() === "settings")
            stack.push(homePage);
    }
    function gotoList() {
        // Normalize from ANY origin (settings/home/sections/chat):
        // collapse to depth 2 (home), then push the list.
        popTo(2);
        if (currentName() === "settings")
            stack.push(homePage);
        if (currentName() === "home")
            stack.push(chatListPage);
    }
    function gotoChat() {
        if (currentName() === "chat")
            return;
        popTo(2);
        if (currentName() === "settings")
            stack.push(homePage);
        if (currentName() === "home")
            stack.push(chatListPage);
        if (currentName() !== "chat")
            stack.push(chatPage);
    }
    function gotoSection(comp, name) {
        popTo(2);
        if (currentName() === "settings")
            stack.push(homePage);
        if (currentName() !== name)
            stack.push(comp);
    }
    function pageTitle(name) {
        switch (name) {
        case "voice": return "Voice Mode";
        case "terminal": return "Terminal";
        case "system": return "System Monitor";
        case "models": return "AI Model Hub";
        case "projects": return "Projects";
        case "viewer": return "File";
        case "chat": return "Chat";
        case "list": return "Chats";
        case "settings": return "Settings";
        default: return "";
        }
    }
    function tabIndexFor(name) {
        if (name === "home")
            return 0;
        if (name === "list" || name === "chat" || name === "voice")
            return 1;
        if (name === "terminal")
            return 2;
        if (name === "system")
            return 3;
        return 4;
    }
    function hasCode(text) {
        return text && text.indexOf("```") >= 0;
    }
    function parseSegments(text) {
        var out = [];
        if (!text)
            return out;
        var parts = text.split("```");
        for (var i = 0; i < parts.length; ++i) {
            if (i % 2 === 0) {
                if (parts[i].trim())
                    out.push({ code: false, lang: "", text: parts[i] });
            } else {
                var body = parts[i];
                var nl = body.indexOf("\n");
                var lang = "";
                if (nl > 0 && nl <= 20 && body.substring(0, nl).indexOf(" ") < 0) {
                    lang = body.substring(0, nl).trim();
                    body = body.substring(nl + 1);
                }
                out.push({ code: true, lang: lang, text: body.replace(/\n$/, "") });
            }
        }
        return out;
    }
    function firstCode(text) {
        var segs = parseSegments(text);
        for (var i = 0; i < segs.length; ++i) {
            if (segs[i].code)
                return segs[i].text;
        }
        return "";
    }
    function lastAssistantText() {
        const msgs = client.messages;
        for (let i = msgs.length - 1; i >= 0; --i) {
            if (msgs[i].role === "assistant" && msgs[i].text)
                return msgs[i].text;
        }
        return "";
    }
    function batteryPct() {
        var b = client.systemData.battery ? String(client.systemData.battery) : "";
        var m = b.match(/(\d+)\s*%/);
        return m ? parseInt(m[1]) : -1;
    }
    function appIcon(name) {
        var n = (name || "").toLowerCase();
        if (n.indexOf("chrome") >= 0 || n.indexOf("chromium") >= 0)
            return "🌐";
        if (n.indexOf("code") >= 0)
            return "💻";
        if (n.indexOf("spotify") >= 0)
            return "🎵";
        if (n.indexOf("firefox") >= 0)
            return "🦊";
        if (n.indexOf("term") >= 0 || n.indexOf("kitty") >= 0 || n.indexOf("alacritty") >= 0)
            return "⌨";
        return "▦";
    }
    function fmtBytes(n) {
        if (n === undefined || n === null)
            return "—";
        if (n >= 1073741824)
            return (n / 1073741824).toFixed(1) + " GB";
        if (n >= 1048576)
            return (n / 1048576).toFixed(1) + " MB";
        if (n >= 1024)
            return (n / 1024).toFixed(1) + " KB";
        return n + " B";
    }

    header: ToolBar {
        visible: !client.locked && !client.splashVisible
        background: Rectangle { color: "#0a0f18" }
        RowLayout {
            anchors.fill: parent
            anchors.margins: 8
            spacing: 8
            ToolButton {
                text: stack.depth > 1 ? "←" : "⚙"
                font.pixelSize: 16
                contentItem: Text {
                    text: parent.text
                    color: "#e6edf3"
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: {
                    if (stack.depth > 1)
                        stack.pop();
                    else
                        gotoSettings();
                }
            }
            Row {
                visible: window.currentName() === "home"
                spacing: 0
                Layout.fillWidth: true
                Label {
                    text: "CODE"
                    color: "#e8f6ff"
                    font.pixelSize: 16
                    font.bold: true
                }
                Label {
                    text: "BEAT"
                    color: window.accent
                    font.pixelSize: 16
                    font.bold: true
                }
            }
            Label {
                visible: window.currentName() !== "home"
                text: window.pageTitle(window.currentName())
                color: "#e8f6ff"
                font.pixelSize: 16
                font.bold: true
                Layout.fillWidth: true
            }
            Row {
                spacing: 5
                visible: window.currentName() === "home"
                Rectangle {
                    width: 9
                    height: 9
                    radius: 4
                    y: 4
                    color: client.connected ? "#34d399" : "#64748b"
                }
                Label {
                    text: client.connected ? "Online" : "Offline"
                    color: client.connected ? "#34d399" : "#64748b"
                    font.pixelSize: 12
                }
            }
            Rectangle {
                visible: window.currentName() !== "home"
                radius: 6
                width: 10
                height: 10
                color: client.connected ? "#34d399" : "#64748b"
            }
        }
    }

    footer: TabBar {
        id: tabBar
        visible: !client.locked && !client.splashVisible
        font.pixelSize: 11
        background: Rectangle { color: "#0a0f18" }
        TabButton {
            text: "🏠 Home"
            onClicked: gotoHome()
        }
        TabButton {
            text: "💬 Chat"
            onClicked: client.activeConversationId ? gotoChat() : gotoList()
        }
        TabButton {
            text: "⌨ Terminal"
            onClicked: gotoSection(terminalPage, "terminal")
        }
        TabButton {
            text: "📊 System"
            onClicked: {
                gotoSection(systemPage, "system");
                client.refreshSystem();
            }
        }
        TabButton {
            text: "⚙ More"
            onClicked: gotoSettings()
        }
    }

    StackView {
        id: stack
        anchors.fill: parent
        initialItem: settingsPage
        onCurrentItemChanged: tabBar.currentIndex = window.tabIndexFor(currentName())
    }

    FileDialog {
        id: filePicker
        title: "Send file to PC"
        onAccepted: {
            var p = selectedFile.toLocalFile();
            if (p)
                client.sendFile(p);
        }
    }

    Timer {
        interval: 130
        running: client.recording || client.voiceLoopActive
        repeat: true
        onTriggered: {
            var a = [];
            var amp = client.recording ? (0.25 + client.voiceLevel * 1.3) : 0.35;
            for (var i = 0; i < 24; ++i)
                a.push(Math.min(40, 4 + Math.random() * 36 * amp));
            window.waveHeights = a;
        }
    }

    // --- Lock overlay (PIN) ---
    Rectangle {
        anchors.fill: parent
        z: 150
        visible: client.locked && !client.splashVisible
        color: window.bg
        // Planet horizon glow at the bottom (mockup backdrop)
        Rectangle {
            anchors.bottom: parent.bottom
            anchors.bottomMargin: -125
            anchors.horizontalCenter: parent.horizontalCenter
            width: parent.width * 1.7
            height: 200
            radius: 100
            color: "#082f49"
            border.color: "#38bdf8"
            border.width: 1.5
            opacity: 0.85
        }
        Label {
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 16
            anchors.horizontalCenter: parent.horizontalCenter
            text: "Smarter. Closer. Always with you."
            color: "#7dd3fc"
            font.pixelSize: 12
        }
        MouseArea { anchors.fill: parent }
        onVisibleChanged: {
            if (visible) {
                window.pinPadVisible = false;
                window.pinEntry = "";
            }
        }
        ColumnLayout {
            anchors.centerIn: parent
            width: parent.width - 60
            spacing: 8
            Image {
                source: "codebeat_icon.png"
                width: 64
                height: 64
                Layout.preferredWidth: 64
                Layout.preferredHeight: 64
                Layout.maximumWidth: 64
                Layout.maximumHeight: 64
                fillMode: Image.PreserveAspectFit
                Layout.alignment: Qt.AlignHCenter
            }
            Label {
                text: "Welcome Back"
                color: "#e8f6ff"
                font.pixelSize: 24
                font.bold: true
                Layout.alignment: Qt.AlignHCenter
            }
            Label {
                text: "Unlock your Codebeat experience"
                color: "#7e93ad"
                Layout.alignment: Qt.AlignHCenter
            }
            Label {
                visible: window.pinPadVisible
                text: "●".repeat(window.pinEntry.length) + "○".repeat(Math.max(0, 4 - window.pinEntry.length))
                color: window.accent
                font.pixelSize: 20
                Layout.alignment: Qt.AlignHCenter
            }
            GridLayout {
                visible: window.pinPadVisible
                columns: 3
                columnSpacing: 10
                rowSpacing: 10
                Layout.alignment: Qt.AlignHCenter
                Repeater {
                    model: ["1", "2", "3", "4", "5", "6", "7", "8", "9", "", "0", "⌫"]
                    RoundButton {
                        text: modelData
                        implicitWidth: 48
                        implicitHeight: 48
                        font.pixelSize: 20
                        enabled: modelData.length > 0
                        onClicked: {
                            if (modelData === "⌫")
                                window.pinEntry = window.pinEntry.substring(0, window.pinEntry.length - 1);
                            else if (window.pinEntry.length < 12)
                                window.pinEntry += modelData;
                        }
                    }
                }
            }
            Button {
                text: "🔒  Enter Password"
                Layout.fillWidth: true
                implicitHeight: 52
                enabled: !window.pinPadVisible || window.pinEntry.length >= 4
                background: Rectangle {
                    radius: 16
                    gradient: Gradient {
                        GradientStop { position: 0.0; color: "#2563eb" }
                        GradientStop { position: 0.55; color: "#7c3aed" }
                        GradientStop { position: 1.0; color: "#db2777" }
                    }
                    opacity: parent.enabled ? 1.0 : 0.45
                }
                onClicked: {
                    if (!window.pinPadVisible)
                        window.pinPadVisible = true;
                    else if (client.verifyPin(window.pinEntry))
                        window.pinEntry = "";
                }
            }
            Button {
                text: "◎  Use Face Recognition"
                Layout.fillWidth: true
                implicitHeight: 48
                background: Rectangle {
                    radius: 16
                    color: "transparent"
                    border.color: window.accent
                    border.width: 1.5
                }
                onClicked: client.attemptBiometric()
            }
            RowLayout {
                Layout.alignment: Qt.AlignHCenter
                spacing: 10
                Rectangle { width: 60; height: 1; color: "#334155" }
                Label { text: "OR"; color: "#64748b"; font.pixelSize: 11 }
                Rectangle { width: 60; height: 1; color: "#334155" }
            }
            Column {
                Layout.alignment: Qt.AlignHCenter
                spacing: 2
                RoundButton {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: "◉"
                    font.pixelSize: 26
                    implicitWidth: 58
                    implicitHeight: 58
                    onClicked: client.attemptBiometric()
                }
                Label {
                    text: "Use Fingerprint"
                    color: "#7e93ad"
                    font.pixelSize: 11
                    anchors.horizontalCenter: parent.horizontalCenter
                }
            }
            Label {
                text: client.statusText
                color: "#fbbf24"
                font.pixelSize: 11
                wrapMode: Text.Wrap
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                Layout.minimumHeight: 34
            }
        }
    }

    // --- Splash overlay ---
    Rectangle {
        anchors.fill: parent
        z: 200
        visible: client.splashVisible
        color: window.bg
        Image {
            anchors.centerIn: parent
            width: 360
            height: 360
            source: "codebeat_icon.png"
            fillMode: Image.PreserveAspectFit
            opacity: 0.14
        }
        Rectangle {
            anchors.fill: parent
            gradient: Gradient {
                GradientStop { position: 0.0; color: "#020617" }
                GradientStop { position: 0.6; color: "#070313" }
                GradientStop { position: 1.0; color: "#020617" }
            }
            opacity: 0.55
        }
        Timer {
            interval: 2200
            running: client.splashVisible
            onTriggered: client.dismissSplash()
        }
        ColumnLayout {
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.top: parent.top
            anchors.topMargin: 80
            width: parent.width - 60
            spacing: 12
            Image {
                source: "codebeat_icon.png"
                width: 190
                height: 190
                Layout.preferredWidth: 190
                Layout.preferredHeight: 190
                Layout.maximumWidth: 190
                Layout.maximumHeight: 190
                fillMode: Image.PreserveAspectFit
                Layout.alignment: Qt.AlignHCenter
            }
            Label {
                text: "CODEBEAT"
                color: "#e8f6ff"
                font.pixelSize: 30
                font.bold: true
                Layout.alignment: Qt.AlignHCenter
            }
            Label {
                text: "AI ASSISTANT"
                color: window.accent
                font.pixelSize: 13
                Layout.alignment: Qt.AlignHCenter
            }
            Label {
                text: "Your Ideas. Your Tools. Your Intelligence."
                color: "#7e93ad"
                Layout.alignment: Qt.AlignHCenter
            }
            Item { implicitHeight: 130 }
            Rectangle {
                width: 220
                height: 6
                radius: 3
                color: "#1e2a3a"
                Layout.alignment: Qt.AlignHCenter
                Rectangle {
                    radius: 3
                    height: parent.height
                    color: window.accent
                    NumberAnimation on width {
                        from: 0
                        to: 220
                        duration: 1800
                    }
                }
            }
            Label {
                text: "🛡  Powered by Local AI"
                color: "#64748b"
                font.pixelSize: 11
                Layout.alignment: Qt.AlignHCenter
            }
        }
        MouseArea { anchors.fill: parent }
    }

    // --- Find-my-phone ringing overlay ---
    Rectangle {
        anchors.fill: parent
        z: 300
        visible: client.ringing
        color: "#b91c1c"
        opacity: 0.95
        Column {
            anchors.centerIn: parent
            spacing: 16
            width: parent.width - 40
            Text {
                text: "📞"
                font.pixelSize: 72
                anchors.horizontalCenter: parent.horizontalCenter
            }
            Label {
                text: "CODEBEAT IS RINGING"
                color: "white"
                font.pixelSize: 24
                font.bold: true
                anchors.horizontalCenter: parent.horizontalCenter
                wrapMode: Text.Wrap
                horizontalAlignment: Text.AlignHCenter
                width: parent.width
            }
            Label {
                text: "Tap anywhere to stop"
                color: "white"
                anchors.horizontalCenter: parent.horizontalCenter
            }
        }
        MouseArea {
            anchors.fill: parent
            onClicked: client.stopRing()
        }
    }

    Component {
        id: settingsPage
        Page {
            objectName: "settings"
            background: Rectangle { color: window.bg }
            ScrollView {
                id: secScroll
                anchors.fill: parent
                clip: true
                ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
            ColumnLayout {
                width: secScroll.availableWidth - 40
                x: 20
                y: 20
                spacing: 14
                Rectangle {
                    Layout.fillWidth: true
                    radius: 14
                    color: "#0d1420"
                    border.color: "#1e2a3a"
                    implicitHeight: 84
                    RowLayout {
                        anchors.fill: parent
                        anchors.margins: 12
                        spacing: 12
                        Rectangle {
                            width: 58
                            height: 58
                            radius: 29
                            color: "#12233a"
                            clip: true
                            Image {
                                anchors.fill: parent
                                source: "codebeat_icon.png"
                                fillMode: Image.PreserveAspectCrop
                            }
                        }
                        Column {
                            spacing: 1
                            Layout.fillWidth: true
                            Label {
                                text: client.statusData.ownerName ? client.statusData.ownerName : "Lestiwege Mufutumari"
                                color: "#e8f6ff"
                                font.pixelSize: 16
                                font.bold: true
                                elide: Text.ElideRight
                                width: parent.width
                            }
                            Label {
                                text: "👑 Owner"
                                color: "#fbbf24"
                                font.pixelSize: 12
                            }
                        }
                    }
                }
                Label {
                    text: "Pair with your PC"
                    color: "#e8f6ff"
                    font.pixelSize: 20
                    font.bold: true
                }
                Label {
                    text: "On your PC, open Settings, then Phone Companion — it shows the address + token. Both devices must be on the same Wi-Fi (or the same Tailscale)."
                    color: "#7e93ad"
                    wrapMode: Text.Wrap
                    Layout.fillWidth: true
                }
                Label { text: "PC address"; color: "#7e93ad" }
                TextField {
                    id: pcField
                    Layout.fillWidth: true
                    text: client.pcUrl
                    color: "#e6edf3"
                    background: Rectangle {
                        color: "#0d1420"
                        radius: 9
                        border.color: "#1e2a3a"
                    }
                }
                Label { text: "Pairing token"; color: "#7e93ad" }
                TextField {
                    id: tokenField
                    Layout.fillWidth: true
                    text: client.token
                    echoMode: TextInput.Password
                    color: "#e6edf3"
                    background: Rectangle {
                        color: "#0d1420"
                        radius: 9
                        border.color: "#1e2a3a"
                    }
                }
                Button {
                    text: "Connect"
                    Layout.fillWidth: true
                    onClicked: {
                        client.pcUrl = pcField.text;
                        client.token = tokenField.text;
                        client.connectToServer();
                    }
                }
                Label {
                    text: "Saved pairing auto-connects when your PC is reachable (same Wi-Fi, or anywhere via Tailscale — see android/README.md)."
                    color: "#64748b"
                    font.pixelSize: 11
                    wrapMode: Text.Wrap
                    Layout.fillWidth: true
                    visible: client.token.length > 0
                }
                Label {
                    text: client.statusText
                    color: client.connected ? "#34d399" : "#fbbf24"
                    wrapMode: Text.Wrap
                    Layout.fillWidth: true
                }
                Button {
                    text: "Continue"
                    visible: client.connected
                    Layout.fillWidth: true
                    onClicked: gotoHome()
                }

                Rectangle {
                    Layout.fillWidth: true
                    radius: 12
                    color: "#0d1420"
                    border.color: "#1e2a3a"
                    implicitHeight: menuCol.implicitHeight + 24
                    Column {
                        id: menuCol
                        anchors.fill: parent
                        anchors.margins: 12
                        spacing: 4
                        Repeater {
                            model: [
                                { icon: "🧠", title: "AI Model Hub", sub: "Manage your AI models", act: "models", tint: "#1e3a8a" },
                                { icon: "🎙", title: "Voice Assistant", sub: "Wake word & voice settings", act: "voice", tint: "#831843" },
                                { icon: "🎨", title: "Appearance", sub: "Accent color & display", act: "appearance", tint: "#581c87" },
                                { icon: "🛡", title: "Privacy & Security", sub: "PIN, biometrics & data", act: "security", tint: "#065f46" },
                                { icon: "ℹ", title: "About Codebeat", sub: "Version 1.0.0", act: "about", tint: "#0c4a6e" }
                            ]
                            ItemDelegate {
                                width: parent.width
                                height: 54
                                contentItem: RowLayout {
                                    spacing: 10
                                    Rectangle {
                                        width: 38
                                        height: 38
                                        radius: 19
                                        color: modelData.tint ? modelData.tint : "#12233a"
                                        Label {
                                            anchors.centerIn: parent
                                            text: modelData.icon
                                            font.pixelSize: 17
                                        }
                                    }
                                    Column {
                                        Layout.fillWidth: true
                                        spacing: 0
                                        Label {
                                            text: modelData.title
                                            color: "#e6edf3"
                                            font.bold: true
                                            font.pixelSize: 14
                                        }
                                        Label {
                                            text: modelData.act === "appearance"
                                                  ? "Accent: " + window.accentNames[window.accentIdx]
                                                  : modelData.sub
                                            color: "#64748b"
                                            font.pixelSize: 11
                                        }
                                    }
                                    Label {
                                        text: "›"
                                        color: "#64748b"
                                        font.pixelSize: 20
                                    }
                                }
                                background: Rectangle { color: "transparent" }
                                onClicked: {
                                    var act = modelData.act;
                                    if (act === "models") {
                                        gotoSection(modelsPage, "models");
                                        client.refreshModels();
                                    } else if (act === "voice") {
                                        gotoSection(voicePage, "voice");
                                    } else if (act === "appearance") {
                                        window.cycleAccent();
                                    } else if (act === "security") {
                                        secScroll.contentY = Math.max(0, securityCard.y - 16);
                                    } else if (act === "about") {
                                        secScroll.contentY = Math.max(0, aboutCard.y - 16);
                                    }
                                }
                            }
                        }
                    }
                }

                Rectangle {
                    id: securityCard
                    Layout.fillWidth: true
                    radius: 12
                    color: "#0d1420"
                    border.color: "#1e2a3a"
                    implicitHeight: secCol.implicitHeight + 24
                    Column {
                        id: secCol
                        anchors.fill: parent
                        anchors.margins: 12
                        spacing: 8
                        Label {
                            text: "SECURITY"
                            color: window.accent
                            font.pixelSize: 11
                            font.bold: true
                        }
                        Label {
                            text: client.pinSet ? "PIN is set — app locks on launch and when backgrounded."
                                                : "No PIN set — app opens freely."
                            color: "#e6edf3"
                            wrapMode: Text.Wrap
                            width: parent.width
                        }
                        TextField {
                            id: pinField
                            width: parent.width
                            echoMode: TextInput.Password
                            inputMethodHints: Qt.ImhDigitsOnly
                            placeholderText: "New PIN (4+ digits)"
                            color: "#e6edf3"
                            background: Rectangle {
                                color: "#0a0f18"
                                radius: 9
                                border.color: "#1e2a3a"
                            }
                        }
                        RowLayout {
                            width: parent.width
                            spacing: 8
                            Button {
                                text: "Set PIN"
                                Layout.fillWidth: true
                                onClicked: {
                                    client.setPin(pinField.text);
                                    pinField.text = "";
                                }
                            }
                            Button {
                                text: "Remove PIN"
                                Layout.fillWidth: true
                                enabled: client.pinSet
                                onClicked: client.clearPin()
                            }
                        }
                        Button {
                            text: "◉  Use Fingerprint / Face"
                            width: parent.width
                            onClicked: client.attemptBiometric()
                        }
                    }
                }

                Rectangle {
                    id: aboutCard
                    Layout.fillWidth: true
                    radius: 12
                    color: "#0d1420"
                    border.color: "#1e2a3a"
                    implicitHeight: aboutCol.implicitHeight + 24
                    Column {
                        id: aboutCol
                        anchors.fill: parent
                        anchors.margins: 12
                        spacing: 6
                        Label {
                            text: "ABOUT"
                            color: window.accent
                            font.pixelSize: 11
                            font.bold: true
                        }
                        Label {
                            text: "Codebeat Companion 1.0.0\nAndroid • Local-first — your PC does the thinking"
                            color: "#7e93ad"
                            wrapMode: Text.Wrap
                            width: parent.width
                        }
                        Button {
                            text: "⎋  Sign Out"
                            width: parent.width
                            implicitHeight: 48
                            background: Rectangle {
                                radius: 16
                                gradient: Gradient {
                                    GradientStop { position: 0.0; color: "#7c3aed" }
                                    GradientStop { position: 1.0; color: "#db2777" }
                                }
                            }
                            onClicked: {
                                client.signOut();
                                gotoSettings();
                            }
                        }
                    }
                }
                Item { Layout.fillHeight: true }
            }
            }
            onVisibleChanged: {
                if (visible) {
                    pcField.text = client.pcUrl;
                    tokenField.text = client.token;
                }
            }
        }
    }

    Component {
        id: homePage
        Page {
            objectName: "home"
            background: Rectangle { color: window.bg }
            onVisibleChanged: {
                if (visible)
                    client.refreshStatus();
            }
            ScrollView {
                id: homeScroll
                anchors.fill: parent
                clip: true
                ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                ColumnLayout {
                    id: homeCol
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.leftMargin: 14
                    anchors.rightMargin: 14
                    anchors.topMargin: 14
                    spacing: 12

                    Rectangle {
                        Layout.fillWidth: true
                        radius: 18
                        color: "#0b1220"
                        border.color: window.accent
                        border.width: 1.5
                        implicitHeight: greetCol.implicitHeight + 28
                        Column {
                            id: greetCol
                            anchors.fill: parent
                            anchors.margins: 14
                            spacing: 4
                            Label {
                                text: (client.statusData.greeting ? client.statusData.greeting : "Codebeat") + " 👋"
                                color: "#e8f6ff"
                                font.pixelSize: 21
                                font.bold: true
                                wrapMode: Text.Wrap
                                width: parent.width
                                horizontalAlignment: Text.AlignHCenter
                            }
                            Label {
                                text: "What would you like to do today?"
                                color: "#7e93ad"
                                font.pixelSize: 13
                                width: parent.width
                                horizontalAlignment: Text.AlignHCenter
                            }
                        }
                    }
                    Label {
                        text: client.statusData.briefing ? client.statusData.briefing
                                                         : "Offline — showing your saved chats. Reconnect to sync."
                        color: "#7e93ad"
                        wrapMode: Text.Wrap
                        Layout.fillWidth: true
                        // Cap layout contribution: unwrapped implicit width
                        // (~900px) would blow out the column width.
                        Layout.maximumWidth: homeScroll.availableWidth - 28
                        // Reserve the online height so tiles don't jump when
                        // the briefing arrives or disappears offline.
                        Layout.minimumHeight: 54
                    }

                    // Big voice orb flanked by waveform bars (mockup layout)
                    Row {
                        Layout.alignment: Qt.AlignHCenter
                        spacing: 4
                        Repeater {
                            model: 6
                            Item {
                                width: 6
                                height: 64
                                Rectangle {
                                    anchors.bottom: parent.bottom
                                    x: 1
                                    width: 4
                                    radius: 2
                                    height: (client.recording || client.voiceLoopActive)
                                            ? (window.waveHeights[index] ? window.waveHeights[index] : 8)
                                            : 8 + ((index * 7) % 20)
                                    color: Qt.hsla(0.52 - (index / 23) * 0.2, 0.9, 0.62, 1)
                                }
                            }
                        }
                        Item {
                            width: 124
                            height: 124
                            Rectangle {
                                anchors.centerIn: parent
                                width: 124
                                height: 124
                                radius: 62
                                color: "transparent"
                                border.color: window.accent
                                border.width: 2
                                opacity: client.recording ? 0.9 : 0.35
                                SequentialAnimation on opacity {
                                    running: client.recording
                                    loops: Animation.Infinite
                                    NumberAnimation { to: 0.15; duration: 700 }
                                    NumberAnimation { to: 0.9; duration: 700 }
                                }
                            }
                            Rectangle {
                                anchors.centerIn: parent
                                width: 104
                                height: 104
                                radius: 52
                                gradient: Gradient {
                                    GradientStop { position: 0.0; color: "#0e7490" }
                                    GradientStop { position: 0.55; color: "#1d4ed8" }
                                    GradientStop { position: 1.0; color: "#7c3aed" }
                                }
                                Label {
                                    anchors.centerIn: parent
                                    text: "🎙︎"
                                    font.pixelSize: 46
                                    color: "white"
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    onClicked: gotoSection(voicePage, "voice")
                                }
                            }
                        }
                        Repeater {
                            model: 6
                            Item {
                                width: 6
                                height: 64
                                Rectangle {
                                    anchors.bottom: parent.bottom
                                    x: 1
                                    width: 4
                                    radius: 2
                                    height: (client.recording || client.voiceLoopActive)
                                            ? (window.waveHeights[23 - index] ? window.waveHeights[23 - index] : 8)
                                            : 8 + (((5 - index) * 7) % 20)
                                    color: Qt.hsla(0.52 - ((23 - index) / 23) * 0.2, 0.9, 0.62, 1)
                                }
                            }
                        }
                    }
                    Label {
                        text: client.recording ? "Listening… speak now" : "Tap the mic — or say Hey Codebeat at your PC"
                        color: "#7e93ad"
                        font.pixelSize: 12
                        Layout.alignment: Qt.AlignHCenter
                    }

                    // Feature tiles
                    GridLayout {
                        columns: 3
                        columnSpacing: 10
                        rowSpacing: 10
                        Layout.fillWidth: true
                        Repeater {
                            model: [
                                { icon: "💬", name: "Chat", sub: "Talk & Ask", act: "chat", tint: "#0c4a6e" },
                                { icon: "⌨", name: "Terminal", sub: "Run Commands", act: "terminal", tint: "#581c87" },
                                { icon: "📁", name: "Projects", sub: "Manage Files", act: "projects", tint: "#713f12" },
                                { icon: "🎙", name: "Voice", sub: "Talk Hands-Free", act: "voice", tint: "#831843" },
                                { icon: "📊", name: "System", sub: "Monitor PC", act: "system", tint: "#065f46" },
                                { icon: "🧠", name: "AI Models", sub: "Switch Models", act: "models", tint: "#1e3a8a" }
                            ]
                            Rectangle {
                                Layout.fillWidth: true
                                implicitHeight: 92
                                radius: 14
                                color: "#0d1420"
                                border.color: "#1e2a3a"
                                Column {
                                    anchors.centerIn: parent
                                    spacing: 3
                                    Rectangle {
                                        width: 44
                                        height: 44
                                        radius: 22
                                        color: modelData.tint ? modelData.tint : "#12233a"
                                        anchors.horizontalCenter: parent.horizontalCenter
                                        Label {
                                            anchors.centerIn: parent
                                            text: modelData.icon
                                            font.pixelSize: 22
                                        }
                                    }
                                    Label {
                                        text: modelData.name
                                        color: "#e6edf3"
                                        font.bold: true
                                        font.pixelSize: 13
                                        anchors.horizontalCenter: parent.horizontalCenter
                                    }
                                    Label {
                                        text: modelData.sub
                                        color: "#64748b"
                                        font.pixelSize: 10
                                        anchors.horizontalCenter: parent.horizontalCenter
                                    }
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    onClicked: {
                                        var act = modelData.act;
                                        if (act === "chat")
                                            gotoList();
                                        else if (act === "terminal")
                                            gotoSection(terminalPage, "terminal");
                                        else if (act === "projects") {
                                            gotoSection(projectsPage, "projects");
                                            client.listFiles();
                                        } else if (act === "voice")
                                            gotoSection(voicePage, "voice");
                                        else if (act === "system") {
                                            gotoSection(systemPage, "system");
                                            client.refreshSystem();
                                        } else if (act === "models") {
                                            gotoSection(modelsPage, "models");
                                            client.refreshModels();
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // Recent activity (latest conversations)
                    Rectangle {
                        Layout.fillWidth: true
                        radius: 12
                        color: "#0d1420"
                        border.color: "#1e2a3a"
                        implicitHeight: Math.max(recentCol.implicitHeight + 24, 150)
                        Column {
                            id: recentCol
                            anchors.fill: parent
                            anchors.margins: 12
                            spacing: 6
                            RowLayout {
                                width: parent.width
                                Label {
                                    text: "RECENT ACTIVITY"
                                    color: window.accent
                                    font.pixelSize: 11
                                    font.bold: true
                                    Layout.fillWidth: true
                                }
                                Label {
                                    text: "View All ›"
                                    color: window.accent
                                    font.pixelSize: 11
                                    MouseArea {
                                        anchors.fill: parent
                                        onClicked: gotoList()
                                    }
                                }
                            }
                            Label {
                                text: "No conversations yet"
                                color: "#7e93ad"
                                visible: !client.conversations || client.conversations.length === 0
                            }
                            Repeater {
                                model: client.conversations
                                ItemDelegate {
                                    width: parent.width
                                    height: index < 3 ? 40 : 0
                                    visible: index < 3
                                    contentItem: RowLayout {
                                        spacing: 8
                                        Label {
                                            text: "‹/›"
                                            color: window.accent
                                            font.family: "Monospace"
                                        }
                                        Label {
                                            text: modelData.title
                                            color: "#e6edf3"
                                            elide: Text.ElideRight
                                            Layout.fillWidth: true
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                        Label {
                                            text: modelData.updatedAt && modelData.updatedAt.length >= 16
                                                  ? modelData.updatedAt.substring(11, 16) : ""
                                            color: "#64748b"
                                            font.pixelSize: 10
                                        }
                                    }
                                    background: Rectangle { color: "transparent" }
                                    onClicked: {
                                        client.openConversation(modelData.id);
                                        gotoChat();
                                    }
                                }
                            }
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        radius: 12
                        color: "#0d1420"
                        border.color: "#1e2a3a"
                        implicitHeight: aiCol.implicitHeight + 24
                        Column {
                            id: aiCol
                            anchors.fill: parent
                            anchors.margins: 12
                            spacing: 6
                            Label {
                                text: "AI ON YOUR PC"
                                color: window.accent
                                font.pixelSize: 11
                                font.bold: true
                            }
                            Label {
                                text: (client.statusData.model ? client.statusData.model : "—") +
                                      (client.statusData.ollamaEnabled ? "  •  Ollama on" : "  •  Ollama off")
                                color: "#e6edf3"
                                font.pixelSize: 16
                                elide: Text.ElideRight
                                width: parent.width
                            }
                            Label {
                                text: (client.statusData.conversations !== undefined ? client.statusData.conversations : "—") +
                                      " conversations  •  " +
                                      (client.statusData.pinned !== undefined ? client.statusData.pinned : "—") +
                                      " pinned"
                                color: "#7e93ad"
                                width: parent.width
                            }
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        radius: 12
                        color: "#0d1420"
                        border.color: "#1e2a3a"
                        implicitHeight: Math.max(remCol.implicitHeight + 24, 78)
                        Column {
                            id: remCol
                            anchors.fill: parent
                            anchors.margins: 12
                            spacing: 6
                            Label {
                                text: "UPCOMING REMINDERS"
                                color: window.accent
                                font.pixelSize: 11
                                font.bold: true
                            }
                            Label {
                                text: "No upcoming reminders"
                                color: "#7e93ad"
                                visible: !client.statusData.reminders || client.statusData.reminders.length === 0
                            }
                            Repeater {
                                model: client.statusData.reminders ? client.statusData.reminders : []
                                Label {
                                    text: "•  " + modelData.text + "  —  " + modelData.when
                                    color: "#e6edf3"
                                    wrapMode: Text.Wrap
                                    width: remCol.width
                                }
                            }
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        radius: 12
                        color: "#0d1420"
                        border.color: "#1e2a3a"
                        implicitHeight: ctlCol.implicitHeight + 24
                        Column {
                            id: ctlCol
                            anchors.fill: parent
                            anchors.margins: 12
                            spacing: 8
                            Label {
                                text: "VOICE"
                                color: window.accent
                                font.pixelSize: 11
                                font.bold: true
                            }
                            RowLayout {
                                width: parent.width
                                spacing: 8
                                Label {
                                    text: "Hands-free standby on PC"
                                    color: "#e6edf3"
                                    Layout.fillWidth: true
                                    wrapMode: Text.Wrap
                                }
                                Switch {
                                    checked: client.standbyEnabled
                                    onToggled: client.setStandby(checked)
                                }
                            }
                            Label {
                                text: "\"Hey Codebeat\" wake word at the PC mic — this controls the desktop's standby listening."
                                color: "#64748b"
                                font.pixelSize: 11
                                wrapMode: Text.Wrap
                                width: parent.width
                            }
                            RowLayout {
                                width: parent.width
                                spacing: 8
                                Label {
                                    text: "Speak replies aloud"
                                    color: "#e6edf3"
                                    Layout.fillWidth: true
                                    wrapMode: Text.Wrap
                                }
                                Switch {
                                    checked: client.speakReplies
                                    onToggled: client.speakReplies = checked
                                }
                            }
                            Label {
                                text: "Replies are synthesized on your PC and played here."
                                color: "#64748b"
                                font.pixelSize: 11
                                wrapMode: Text.Wrap
                                width: parent.width
                            }
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        radius: 12
                        color: "#0d1420"
                        border.color: "#1e2a3a"
                        implicitHeight: clipCol.implicitHeight + 24
                        Column {
                            id: clipCol
                            anchors.fill: parent
                            anchors.margins: 12
                            spacing: 8
                            Label {
                                text: "PHONE ↔ PC"
                                color: window.accent
                                font.pixelSize: 11
                                font.bold: true
                            }
                            Label {
                                text: "Phone battery: " + (client.phoneBatteryText ? client.phoneBatteryText : "—")
                                color: "#e6edf3"
                                width: parent.width
                            }
                            RowLayout {
                                width: parent.width
                                spacing: 8
                                Button {
                                    text: "⧉  Copy → PC"
                                    Layout.fillWidth: true
                                    onClicked: client.pushClipboard()
                                }
                                Button {
                                    text: "⧉  PC → Phone"
                                    Layout.fillWidth: true
                                    onClicked: client.pullClipboard()
                                }
                            }
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        radius: 12
                        color: "#0d1420"
                        border.color: "#1e2a3a"
                        implicitHeight: pwrCol.implicitHeight + 24
                        Column {
                            id: pwrCol
                            anchors.fill: parent
                            anchors.margins: 12
                            spacing: 8
                            Label {
                                text: "PC CONTROL"
                                color: window.accent
                                font.pixelSize: 11
                                font.bold: true
                            }
                            RowLayout {
                                width: parent.width
                                spacing: 8
                                Button {
                                    text: "🔒  Lock PC"
                                    Layout.fillWidth: true
                                    onClicked: client.lockPc()
                                }
                            }
                            RowLayout {
                                width: parent.width
                                spacing: 8
                                RoundButton {
                                    text: "⏮"
                                    Layout.fillWidth: true
                                    onClicked: client.mediaAction("prev")
                                }
                                RoundButton {
                                    text: "▶⏸"
                                    Layout.fillWidth: true
                                    onClicked: client.mediaAction("playpause")
                                }
                                RoundButton {
                                    text: "⏭"
                                    Layout.fillWidth: true
                                    onClicked: client.mediaAction("next")
                                }
                                RoundButton {
                                    text: "🔉−"
                                    Layout.fillWidth: true
                                    onClicked: client.mediaAction("voldn")
                                }
                                RoundButton {
                                    text: "🔉+"
                                    Layout.fillWidth: true
                                    onClicked: client.mediaAction("volup")
                                }
                            }
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        radius: 12
                        color: "#0d1420"
                        border.color: "#1e2a3a"
                        implicitHeight: haCol.implicitHeight + 24
                        Column {
                            id: haCol
                            anchors.fill: parent
                            anchors.margins: 12
                            spacing: 8
                            Label {
                                text: "SMART HOME"
                                color: window.accent
                                font.pixelSize: 11
                                font.bold: true
                            }
                            RowLayout {
                                width: parent.width
                                spacing: 8
                                Button {
                                    text: "💡 Lights On"
                                    Layout.fillWidth: true
                                    enabled: client.statusData.haConfigured === true
                                    onClicked: client.smartHome("light", "", "on")
                                }
                                Button {
                                    text: "🌙 Lights Off"
                                    Layout.fillWidth: true
                                    enabled: client.statusData.haConfigured === true
                                    onClicked: client.smartHome("light", "", "off")
                                }
                            }
                            Label {
                                text: "Set CODEBEAT_HA_URL on the PC to enable (Home Assistant)."
                                color: "#64748b"
                                font.pixelSize: 11
                                wrapMode: Text.Wrap
                                width: parent.width
                                visible: client.statusData.haConfigured !== true
                            }
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        radius: 12
                        color: "#0d1420"
                        border.color: "#1e2a3a"
                        implicitHeight: fileCol.implicitHeight + 24
                        Column {
                            id: fileCol
                            anchors.fill: parent
                            anchors.margins: 12
                            spacing: 8
                            Label {
                                text: "FILES & FIND"
                                color: window.accent
                                font.pixelSize: 11
                                font.bold: true
                            }
                            RowLayout {
                                width: parent.width
                                spacing: 8
                                Button {
                                    text: "📁  Send file…"
                                    Layout.fillWidth: true
                                    onClicked: filePicker.open()
                                }
                                Button {
                                    text: "📷  Latest photo"
                                    Layout.fillWidth: true
                                    onClicked: client.sendLatestPhoto()
                                }
                            }
                            RowLayout {
                                width: parent.width
                                spacing: 8
                                Button {
                                    text: "🔔  Ring my phone (test)"
                                    Layout.fillWidth: true
                                    onClicked: client.ringPhone()
                                }
                            }
                            Label {
                                text: "Files land in ~/Downloads/Codebeat on the PC. The PC (or voice) can ring this phone too — it checks every ~15s while connected."
                                color: "#64748b"
                                font.pixelSize: 11
                                wrapMode: Text.Wrap
                                width: parent.width
                            }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        Button {
                            text: "💬  Chats"
                            Layout.fillWidth: true
                            onClicked: gotoList()
                        }
                        Button {
                            text: "+  New Chat"
                            Layout.fillWidth: true
                            onClicked: {
                                client.newConversation();
                                gotoChat();
                            }
                        }
                    }
                    Button {
                        text: "↻  Refresh status"
                        Layout.fillWidth: true
                        onClicked: client.refreshStatus()
                    }
                    Label {
                        text: client.statusText
                        color: client.connected ? "#34d399" : "#fbbf24"
                        font.pixelSize: 11
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }
                    Item { Layout.fillHeight: true }
                }
            }
        }
    }

    Component {
        id: chatListPage
        Page {
            objectName: "list"
            background: Rectangle { color: window.bg }
            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 14
                spacing: 10
                Button {
                    text: "+  New Chat"
                    Layout.fillWidth: true
                    onClicked: {
                        client.newConversation();
                        gotoChat();
                    }
                }
                ListView {
                    id: listView
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    spacing: 6
                    model: client.conversations
                    delegate: ItemDelegate {
                        width: ListView.view.width
                        height: 48
                        contentItem: RowLayout {
                            spacing: 8
                            Label {
                                text: (modelData.pinned ? "📌 " : "") + modelData.title
                                color: "#e6edf3"
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                                verticalAlignment: Text.AlignVCenter
                            }
                            Label {
                                text: modelData.updatedAt && modelData.updatedAt.length >= 16
                                      ? modelData.updatedAt.substring(11, 16) : ""
                                color: "#64748b"
                                font.pixelSize: 10
                            }
                        }
                        background: Rectangle {
                            color: modelData.id === client.activeConversationId ? "#123a52" : "#0d1420"
                            radius: 10
                        }
                        onClicked: {
                            client.openConversation(modelData.id);
                            gotoChat();
                        }
                    }
                }
                Label {
                    visible: !client.conversations || client.conversations.length === 0
                    text: client.connected ? "No conversations yet — tap + New Chat to start one."
                                           : "No saved chats on this phone yet.\nConnect once and they'll be cached here for offline use."
                    color: "#64748b"
                    wrapMode: Text.Wrap
                    horizontalAlignment: Text.AlignHCenter
                    Layout.fillWidth: true
                }
                Label {
                    text: client.statusText
                    color: client.connected ? "#34d399" : "#fbbf24"
                    font.pixelSize: 11
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
            }
        }
    }

    Component {
        id: chatPage
        Page {
            objectName: "chat"
            background: Rectangle { color: window.bg }
            ColumnLayout {
                anchors.fill: parent
                spacing: 0
                RowLayout {
                    Layout.fillWidth: true
                    Layout.margins: 8
                    spacing: 8
                    ToolButton {
                        text: "←"
                        onClicked: stack.pop()
                    }
                    Image {
                        source: "codebeat_icon.png"
                        width: 38
                        height: 38
                        Layout.preferredWidth: 38
                        Layout.preferredHeight: 38
                        Layout.maximumWidth: 38
                        Layout.maximumHeight: 38
                        fillMode: Image.PreserveAspectFit
                    }
                    Column {
                        spacing: 0
                        Label {
                            text: "Codebeat"
                            color: "#e8f6ff"
                            font.bold: true
                            font.pixelSize: 15
                        }
                        Row {
                            spacing: 5
                            Rectangle {
                                width: 8
                                height: 8
                                radius: 4
                                y: 3
                                color: client.connected ? "#34d399" : "#64748b"
                            }
                            Label {
                                text: client.connected ? "Online" : "Offline"
                                color: client.connected ? "#34d399" : "#64748b"
                                font.pixelSize: 11
                            }
                        }
                    }
                    Item { Layout.fillWidth: true }
                    RoundButton {
                        text: "⋮"
                        onClicked: chatMenu.open()
                        Menu {
                            id: chatMenu
                            MenuItem {
                                text: "🔊 Speak last reply"
                                onTriggered: {
                                    var t = lastAssistantText();
                                    if (t)
                                        client.speakText(t);
                                }
                            }
                            MenuItem {
                                text: "⧉ Copy last reply"
                                onTriggered: client.copyText(lastAssistantText())
                            }
                            MenuItem {
                                text: "🗑 Delete conversation"
                                onTriggered: {
                                    client.deleteConversation(client.activeConversationId);
                                    stack.pop();
                                }
                            }
                        }
                    }
                }
                ListView {
                    id: msgView
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    spacing: 8
                    model: client.messages
                    delegate: ItemDelegate {
                        id: msgDelegate
                        width: ListView.view.width
                        height: bubbleOuter.implicitHeight + 12
                        background: Rectangle { color: "transparent" }
                        contentItem: Column {
                            id: bubbleOuter
                            anchors.fill: parent
                            anchors.margins: 6
                            spacing: 6
                            RowLayout {
                                width: parent.width
                                spacing: 0
                                Item { Layout.fillWidth: modelData.role === "user" }
                                Item {
                                    visible: modelData.role !== "user"
                                    Layout.alignment: Qt.AlignTop
                                    implicitWidth: visible ? 34 : 0
                                    implicitHeight: 34
                                    Rectangle {
                                        anchors.fill: parent
                                        radius: 17
                                        color: "#12233a"
                                        clip: true
                                        Image {
                                            anchors.fill: parent
                                            source: "codebeat_icon.png"
                                            fillMode: Image.PreserveAspectCrop
                                        }
                                    }
                                }
                                Rectangle {
                                    id: bubbleRect
                                    radius: 12
                                    color: modelData.role === "user" ? "#123a52"
                                          : modelData.role === "system" ? "#3a2a12"
                                          : "#111826"
                                    implicitWidth: modelData.role === "user"
                                        ? Math.min(tm.width + 20, msgDelegate.width * 0.82)
                                        : msgDelegate.width * 0.88
                                    implicitHeight: bubbleInner.implicitHeight + 16
                                    TextMetrics {
                                        id: tm
                                        text: modelData.text
                                        font: plainText.font
                                    }
                                    Column {
                                        id: bubbleInner
                                        anchors.fill: parent
                                        anchors.margins: 8
                                        spacing: 6
                                        Label {
                                            id: plainText
                                            visible: false
                                            text: modelData.text
                                            font.pixelSize: 14
                                        }
                                        Repeater {
                                            model: window.parseSegments(modelData.text)
                                            Column {
                                                width: bubbleInner.width
                                                spacing: 4
                                                Label {
                                                    visible: !modelData.code
                                                    text: modelData.text
                                                    color: modelData.role === "system" ? "#fbbf24" : "#e6edf3"
                                                    wrapMode: Text.Wrap
                                                    width: parent.width
                                                    font.pixelSize: 14
                                                }
                                                Rectangle {
                                                    visible: modelData.code
                                                    width: parent.width
                                                    implicitHeight: codeCol.implicitHeight + 16
                                                    radius: 8
                                                    color: "#0a0f18"
                                                    border.color: "#1e2a3a"
                                                    Column {
                                                        id: codeCol
                                                        anchors.fill: parent
                                                        anchors.margins: 8
                                                        spacing: 4
                                                        RowLayout {
                                                            width: parent.width
                                                            Label {
                                                                text: modelData.lang ? modelData.lang : "code"
                                                                color: window.accent
                                                                font.family: "Monospace"
                                                                font.pixelSize: 11
                                                                Layout.fillWidth: true
                                                            }
                                                            Button {
                                                                text: "⧉ Copy"
                                                                implicitHeight: 28
                                                                onClicked: client.copyText(modelData.text)
                                                            }
                                                        }
                                                        Label {
                                                            text: window.colorizeCode(modelData.text)
                                                            textFormat: Text.RichText
                                                            color: "#e2e8f0"
                                                            font.family: "Monospace"
                                                            font.pixelSize: 12
                                                            wrapMode: Text.Wrap
                                                            width: parent.width
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                                Item { Layout.fillWidth: modelData.role !== "user" }
                            }
                            Label {
                                visible: modelData.role === "user"
                                text: client.busy ? "✓" : "✓✓"
                                color: window.accent
                                font.pixelSize: 10
                                anchors.right: parent.right
                            }
                            Row {
                                visible: modelData.role === "assistant" && window.hasCode(modelData.text)
                                height: visible ? 32 : 0
                                spacing: 8
                                Button {
                                    text: "▶ Run"
                                    implicitHeight: 32
                                    onClicked: {
                                        client.runTerminalCommand(window.firstCode(modelData.text));
                                        gotoSection(terminalPage, "terminal");
                                    }
                                }
                                Button {
                                    text: "Explain"
                                    implicitHeight: 32
                                    onClicked: client.sendMessage("Explain this code:\n" + window.firstCode(modelData.text))
                                }
                                Button {
                                    text: "Modify"
                                    implicitHeight: 32
                                    onClicked: {
                                        composer.text = "Modify this code:\n" + window.firstCode(modelData.text);
                                        client.composerText = composer.text;
                                        composer.forceActiveFocus();
                                    }
                                }
                            }
                        }
                    }
                    onCountChanged: positionViewAtEnd()
                }
                Label {
                    text: client.busy ? "Codebeat is working…" : client.statusText
                    color: "#7e93ad"
                    font.pixelSize: 11
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                    Layout.leftMargin: 12
                    Layout.rightMargin: 12
                }
                Rectangle {
                    Layout.fillWidth: true
                    Layout.margins: 10
                    implicitHeight: 52
                    radius: 26
                    color: "#0d1420"
                    border.color: "#00d8ff"
                    border.width: 1.2
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 6
                        anchors.rightMargin: 6
                        spacing: 4
                        RoundButton {
                            text: "📎"
                            enabled: client.connected && !client.busy
                            onClicked: filePicker.open()
                            ToolTip.text: "Send file to PC"
                            ToolTip.visible: hovered
                            ToolTip.delay: 600
                        }
                        TextField {
                            id: composer
                            Layout.fillWidth: true
                            placeholderText: "Message Codebeat…"
                            text: client.composerText
                            onTextEdited: {
                                if (text !== client.composerText)
                                    client.composerText = text;
                            }
                            onAccepted: sendBtn.clicked()
                            background: Rectangle { color: "transparent" }
                        }
                        MicButton {}
                        RoundButton {
                            text: "🔊"
                            enabled: client.connected && !client.busy
                            onClicked: {
                                var t = lastAssistantText();
                                if (t)
                                    client.speakText(t);
                            }
                            ToolTip.text: "Speak last reply"
                            ToolTip.visible: hovered
                            ToolTip.delay: 600
                        }
                        RoundButton {
                            id: sendBtn
                            text: "↑"
                            enabled: !client.busy
                            implicitWidth: 42
                            implicitHeight: 42
                            background: Rectangle {
                                radius: 21
                                gradient: Gradient {
                                    GradientStop { position: 0.0; color: "#2563eb" }
                                    GradientStop { position: 1.0; color: "#7c3aed" }
                                }
                                opacity: parent.enabled ? 1.0 : 0.45
                            }
                            onClicked: client.sendMessage(composer.text)
                        }
                    }
                }
            }
            BusyIndicator {
                visible: client.busy
                anchors.centerIn: parent
                running: visible
            }
        }
    }

    Component {
        id: voicePage
        Page {
            objectName: "voice"
            background: Rectangle { color: window.bg }
            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 20
                spacing: 14
                Label {
                    text: client.recording ? "Listening…" : (client.voiceLoopActive ? "Voice mode on" : "Voice Mode")
                    color: "#e8f6ff"
                    font.pixelSize: 22
                    font.bold: true
                    Layout.alignment: Qt.AlignHCenter
                }
                Label {
                    text: client.voiceLoopActive ? "Speak freely — no wake word needed here.\nCodebeat replies out loud."
                                                : "Continuous hands-free conversation.\nSpoken responses included."
                    color: "#7e93ad"
                    wrapMode: Text.Wrap
                    horizontalAlignment: Text.AlignHCenter
                    Layout.fillWidth: true
                }
                Item {
                    Layout.fillWidth: true
                    implicitHeight: 220
                    Rectangle {
                        anchors.centerIn: parent
                        width: 216
                        height: 216
                        radius: 108
                        color: "transparent"
                        border.color: "#7c3aed"
                        border.width: 1.5
                        opacity: 0.35
                    }
                    Rectangle {
                        anchors.centerIn: parent
                        width: 192
                        height: 192
                        radius: 96
                        color: "transparent"
                        border.color: "#2563eb"
                        border.width: 1.5
                        opacity: 0.5
                    }
                    Rectangle {
                        anchors.centerIn: parent
                        width: 170
                        height: 170
                        radius: 85
                        color: "transparent"
                        border.color: window.accent
                        border.width: 2
                        opacity: client.recording ? 0.9 : 0.35
                        SequentialAnimation on opacity {
                            running: client.recording
                            loops: Animation.Infinite
                            NumberAnimation { to: 0.15; duration: 700 }
                            NumberAnimation { to: 0.9; duration: 700 }
                        }
                    }
                    Rectangle {
                        anchors.centerIn: parent
                        width: 130
                        height: 130
                        radius: 65
                        color: client.recording ? "#123a52" : "#0d1420"
                        border.color: "#00d8ff"
                        border.width: 1.2
                        Label {
                            anchors.centerIn: parent
                            text: "🎙"
                            font.pixelSize: 52
                        }
                    }
                }
                Row {
                    Layout.alignment: Qt.AlignHCenter
                    spacing: 4
                    Repeater {
                        model: 24
                        Item {
                            width: 7
                            height: 44
                            Rectangle {
                                anchors.bottom: parent.bottom
                                x: 1
                                width: 5
                                radius: 2
                                height: window.waveHeights[index] ? window.waveHeights[index] : 8
                                color: Qt.hsla(0.52 - (index / 23) * 0.2, 0.9, 0.62, 1)
                            }
                        }
                    }
                }
                Label {
                    text: client.statusText
                    color: client.connected ? "#34d399" : "#fbbf24"
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                    horizontalAlignment: Text.AlignHCenter
                    Layout.fillWidth: true
                }
                Button {
                    text: client.voiceLoopActive ? "⏹  Stop Listening" : "▶  Start Listening"
                    Layout.fillWidth: true
                    implicitHeight: 52
                    background: Rectangle {
                        radius: 16
                        gradient: Gradient {
                            GradientStop { position: 0.0; color: client.voiceLoopActive ? "#7c3aed" : "#2563eb" }
                            GradientStop { position: 1.0; color: client.voiceLoopActive ? "#db2777" : "#7c3aed" }
                        }
                    }
                    onClicked: {
                        if (client.voiceLoopActive)
                            client.stopVoiceLoop();
                        else
                            client.startVoiceLoop();
                    }
                }
                Label {
                    text: "Runs while the app is open. True background wake-word (screen off / other apps) needs an Android foreground service — next step."
                    color: "#64748b"
                    font.pixelSize: 11
                    wrapMode: Text.Wrap
                    Layout.fillWidth: true
                }
                Item { Layout.fillHeight: true }
            }
        }
    }

    Component {
        id: terminalPage
        Page {
            objectName: "terminal"
            property int shellCount: 2
            background: Rectangle { color: window.bg }
            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 12
                spacing: 8
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Repeater {
                        model: shellCount
                        Button {
                            text: "Shell " + (index + 1)
                            highlighted: client.terminalSession === ("shell" + (index + 1))
                            background: Rectangle {
                                radius: 18
                                color: client.terminalSession === ("shell" + (index + 1)) ? "#164e63" : "#0d1420"
                                border.color: client.terminalSession === ("shell" + (index + 1)) ? "#22d3ee" : "#1e2a3a"
                            }
                            onClicked: client.switchTerminalSession("shell" + (index + 1))
                        }
                    }
                    RoundButton {
                        text: "+"
                        visible: shellCount < 5
                        onClicked: {
                            shellCount++;
                            client.switchTerminalSession("shell" + shellCount);
                        }
                    }
                }
                Label {
                    text: "PC terminal — " + (client.terminalCwd ? client.terminalCwd : "~")
                    color: "#64748b"
                    font.pixelSize: 11
                    font.family: "Monospace"
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    radius: 12
                    color: "#05070c"
                    border.color: "#1e2a3a"
                    ListView {
                        id: termView
                        anchors.fill: parent
                        anchors.margins: 10
                        clip: true
                        spacing: 2
                        model: client.terminalLines
                        delegate: Label {
                            text: modelData.text
                            color: modelData.kind === "cmd" ? "#22d3ee"
                                  : modelData.kind === "err" ? "#f87171" : "#cbd5e1"
                            font.family: "Monospace"
                            font.pixelSize: 12
                            wrapMode: Text.Wrap
                            width: termView.width
                        }
                        onCountChanged: positionViewAtEnd()
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    TextField {
                        id: termInput
                        Layout.fillWidth: true
                        placeholderText: "command… (e.g. git status)"
                        font.family: "Monospace"
                        color: "#e6edf3"
                        onAccepted: runBtn.clicked()
                        background: Rectangle {
                            color: "#0d1420"
                            radius: 9
                            border.color: "#1e2a3a"
                        }
                    }
                    Button {
                        id: runBtn
                        text: "▶ Run"
                        enabled: !client.busyTerminal && termInput.text.trim().length > 0
                        onClicked: {
                            client.runTerminalCommand(termInput.text);
                            termInput.text = "";
                        }
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Button {
                        text: "Git Status"
                        Layout.fillWidth: true
                        onClicked: client.runTerminalCommand("(cd ~/Desktop/projects/M1/codebeat && git status -sb)")
                    }
                    Button {
                        text: "Diff"
                        Layout.fillWidth: true
                        onClicked: client.runTerminalCommand("(cd ~/Desktop/projects/M1/codebeat && git --no-pager diff --stat)")
                    }
                    Button {
                        text: "Tests"
                        Layout.fillWidth: true
                        onClicked: client.runTerminalCommand("ctest --test-dir ~/Desktop/projects/M1/codebeat/build_gui --output-on-failure")
                    }
                    Button {
                        text: "Log"
                        Layout.fillWidth: true
                        onClicked: client.runTerminalCommand("(cd ~/Desktop/projects/M1/codebeat && git --no-pager log --oneline -5)")
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Button {
                        text: "Clear"
                        Layout.fillWidth: true
                        onClicked: client.clearTerminal()
                    }
                    Button {
                        text: "⧉ Copy"
                        Layout.fillWidth: true
                        onClicked: {
                            var s = "";
                            for (var i = 0; i < client.terminalLines.length; ++i)
                                s += client.terminalLines[i].text + "\n";
                            client.copyText(s);
                        }
                    }
                }
                Label {
                    text: client.busyTerminal ? "Running on PC…" : client.statusText
                    color: "#64748b"
                    font.pixelSize: 11
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
            }
        }
    }

    Component {
        id: systemPage
        Page {
            objectName: "system"
            background: Rectangle { color: window.bg }
            onVisibleChanged: {
                if (visible)
                    client.refreshSystem();
            }

            property real netPrevRx: -1
            Timer {
                interval: 5000
                running: visible
                repeat: true
                onTriggered: {
                    client.refreshSystem();
                    var rx = client.systemData.netRxBytes;
                    if (rx !== undefined && netPrevRx >= 0) {
                        var delta = Math.max(0, rx - netPrevRx);
                        var h = window.netHistory.slice();
                        h.push(delta);
                        while (h.length > 40)
                            h.shift();
                        window.netHistory = h;
                    }
                    if (rx !== undefined)
                        netPrevRx = rx;
                }
            }

            component Gauge: Item {
                property real value: 0
                property string label: ""
                property string centerText: ""
                property color accentColor: "#22d3ee"
                width: 110
                height: 110
                onValueChanged: gaugeCanvas.requestPaint()
                Canvas {
                    id: gaugeCanvas
                    anchors.fill: parent
                    onPaint: {
                        var ctx = getContext("2d");
                        ctx.resetTransform();
                        ctx.clearRect(0, 0, width, height);
                        ctx.lineWidth = 9;
                        ctx.strokeStyle = "#1e2a3a";
                        ctx.beginPath();
                        ctx.arc(width / 2, height / 2, width / 2 - 8, 0, Math.PI * 2);
                        ctx.stroke();
                        ctx.strokeStyle = value > 85 ? "#f87171" : accentColor;
                        ctx.beginPath();
                        ctx.arc(width / 2, height / 2, width / 2 - 8, -Math.PI / 2,
                                -Math.PI / 2 + Math.PI * 2 * Math.max(0, Math.min(1, value)));
                        ctx.stroke();
                    }
                }
                Column {
                    anchors.centerIn: parent
                    spacing: 0
                    Label {
                        text: parent.parent.centerText
                        color: "#e6edf3"
                        font.pixelSize: 19
                        font.bold: true
                        anchors.horizontalCenter: parent.horizontalCenter
                    }
                    Label {
                        text: parent.parent.label
                        color: "#64748b"
                        font.pixelSize: 10
                        anchors.horizontalCenter: parent.horizontalCenter
                    }
                }
            }

            ScrollView {
                id: sysScroll
                anchors.fill: parent
                clip: true
                ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                ColumnLayout {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.leftMargin: 14
                    anchors.rightMargin: 14
                    anchors.topMargin: 14
                    spacing: 14
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        Gauge {
                            Layout.fillWidth: true
                            accentColor: "#22d3ee"
                            value: (client.systemData.cpuPercent || 0) / 100
                            centerText: Math.round(client.systemData.cpuPercent || 0) + "%"
                            label: "CPU"
                        }
                        Gauge {
                            Layout.fillWidth: true
                            accentColor: "#34d399"
                            value: (client.systemData.memUsedPercent || 0) / 100
                            centerText: Math.round(client.systemData.memUsedPercent || 0) + "%"
                            label: "RAM"
                        }
                        Gauge {
                            Layout.fillWidth: true
                            accentColor: "#a78bfa"
                            value: client.systemData.diskTotalGb > 0
                                   ? 1 - client.systemData.diskFreeGb / client.systemData.diskTotalGb : 0
                            centerText: client.systemData.diskTotalGb > 0
                                        ? Math.round(100 * (1 - client.systemData.diskFreeGb / client.systemData.diskTotalGb)) + "%" : "—"
                            label: "DISK"
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        Gauge {
                            Layout.fillWidth: true
                            accentColor: "#facc15"
                            value: window.batteryPct() >= 0 ? window.batteryPct() / 100 : 0
                            centerText: window.batteryPct() >= 0 ? window.batteryPct() + "%" : "🔋"
                            label: "BATTERY"
                        }
                        Gauge {
                            Layout.fillWidth: true
                            accentColor: "#fb923c"
                            value: Math.min(1, (client.systemData.load1 || 0) / 8)
                            centerText: (client.systemData.load1 || 0).toFixed(1)
                            label: "LOAD"
                        }
                        Gauge {
                            Layout.fillWidth: true
                            accentColor: "#38bdf8"
                            value: client.systemData.uptimeSecs > 0 ? Math.min(1, client.systemData.uptimeSecs / 86400) : 0
                            centerText: client.systemData.uptimeSecs > 3600
                                        ? Math.round(client.systemData.uptimeSecs / 3600) + "h"
                                        : Math.round((client.systemData.uptimeSecs || 0) / 60) + "m"
                            label: "UPTIME"
                        }
                    }
                    Rectangle {
                        Layout.fillWidth: true
                        radius: 12
                        color: "#0d1420"
                        border.color: "#1e2a3a"
                        implicitHeight: netCol.implicitHeight + 24
                        Column {
                            id: netCol
                            anchors.fill: parent
                            anchors.margins: 12
                            spacing: 6
                            Label {
                                text: "NETWORK (PC, cumulative)"
                                color: window.accent
                                font.pixelSize: 11
                                font.bold: true
                            }
                            Label {
                                text: client.systemData.rxPerSec !== undefined
                                      ? "↑  " + window.fmtBytes(client.systemData.txPerSec) + "/s    ↓  " + window.fmtBytes(client.systemData.rxPerSec) + "/s"
                                      : "↓  " + window.fmtBytes(client.systemData.netRxBytes) +
                                        " received    ↑  " + window.fmtBytes(client.systemData.netTxBytes) + " sent"
                                color: "#e6edf3"
                                width: parent.width
                            }
                            Label {
                                text: "RAM: " + Math.round((client.systemData.memTotalMb || 0) * (client.systemData.memUsedPercent || 0) / 100) +
                                      " / " + (client.systemData.memTotalMb || "—") + " MB used"
                                color: "#7e93ad"
                                width: parent.width
                            }
                            Label {
                                text: "Disk free: " + (client.systemData.diskFreeGb !== undefined ? client.systemData.diskFreeGb + " GB" : "—") +
                                      " of " + (client.systemData.diskTotalGb || "—") + " GB"
                                color: "#7e93ad"
                                width: parent.width
                            }
                            Canvas {
                                id: spark
                                width: parent.width
                                height: 56
                                Connections {
                                    target: window
                                    function onNetHistoryChanged() { spark.requestPaint(); }
                                }
                                onPaint: {
                                    var ctx = getContext("2d");
                                    ctx.resetTransform();
                                    ctx.clearRect(0, 0, width, height);
                                    var h = window.netHistory;
                                    if (!h || h.length < 2)
                                        return;
                                    var min = Math.min.apply(null, h);
                                    var max = Math.max.apply(null, h);
                                    if (max - min < 1)
                                        max = min + 1;
                                    ctx.strokeStyle = "#22d3ee";
                                    ctx.lineWidth = 2;
                                    ctx.beginPath();
                                    for (var i = 0; i < h.length; ++i) {
                                        var x = i / (h.length - 1) * width;
                                        var y = height - 4 - ((h[i] - min) / (max - min)) * (height - 10);
                                        if (i === 0)
                                            ctx.moveTo(x, y);
                                        else
                                            ctx.lineTo(x, y);
                                    }
                                    ctx.stroke();
                                    ctx.lineTo(width, height);
                                    ctx.lineTo(0, height);
                                    ctx.closePath();
                                    ctx.fillStyle = "rgba(34,211,238,0.15)";
                                    ctx.fill();
                                }
                            }
                        }
                    }
                    Rectangle {
                        Layout.fillWidth: true
                        radius: 12
                        color: "#0d1420"
                        border.color: "#1e2a3a"
                        implicitHeight: appsCol.implicitHeight + 24
                        Column {
                            id: appsCol
                            anchors.fill: parent
                            anchors.margins: 12
                            spacing: 6
                            RowLayout {
                                width: parent.width
                                Label {
                                    text: "ACTIVE APPS"
                                    color: window.accent
                                    font.pixelSize: 11
                                    font.bold: true
                                    Layout.fillWidth: true
                                }
                                Label {
                                    text: (client.systemData.apps ? client.systemData.apps.length : 0) + " shown"
                                    color: "#64748b"
                                    font.pixelSize: 11
                                }
                            }
                            Repeater {
                                model: client.systemData.apps ? client.systemData.apps : []
                                RowLayout {
                                    width: parent.width
                                    spacing: 10
                                    Label {
                                        text: window.appIcon(modelData)
                                        font.pixelSize: 16
                                    }
                                    Label {
                                        text: modelData
                                        color: "#e6edf3"
                                        font.family: "Monospace"
                                        font.pixelSize: 12
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }
                                }
                            }
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        radius: 12
                        color: (client.systemData.cpuPercent || 0) < 90 ? "#0c1f1a" : "#2a1215"
                        border.color: (client.systemData.cpuPercent || 0) < 90 ? "#134e4a" : "#7f1d1d"
                        implicitHeight: healthCol.implicitHeight + 20
                        RowLayout {
                            id: healthCol
                            anchors.fill: parent
                            anchors.margins: 10
                            spacing: 10
                            Label {
                                text: !client.systemData.memTotalMb ? "📴"
                                    : (client.systemData.cpuPercent || 0) < 90 ? "✅" : "⚠"
                                font.pixelSize: 22
                            }
                            Column {
                                Layout.fillWidth: true
                                Label {
                                    text: !client.systemData.memTotalMb ? "No system data"
                                        : (client.systemData.cpuPercent || 0) < 90 ? "System Healthy" : "System Under Load"
                                    color: "#e6edf3"
                                    font.bold: true
                                }
                                Label {
                                    text: !client.systemData.memTotalMb ? "Connect to your PC to load stats"
                                        : (client.systemData.cpuPercent || 0) < 90 ? "All systems are normal" : "CPU is high — check running apps"
                                    color: "#7e93ad"
                                    font.pixelSize: 11
                                }
                            }
                        }
                    }
                    Button {
                        text: "↻  Refresh"
                        Layout.fillWidth: true
                        onClicked: client.refreshSystem()
                    }
                    Label {
                        text: client.statusText
                        color: client.connected ? "#34d399" : "#fbbf24"
                        font.pixelSize: 11
                        wrapMode: Text.Wrap
                        Layout.fillWidth: true
                    }
                    Item { Layout.fillHeight: true }
                }
            }
        }
    }

    Component {
        id: modelsPage
        Page {
            objectName: "models"
            background: Rectangle { color: window.bg }
            onVisibleChanged: {
                if (visible)
                    client.refreshModels();
            }
            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 14
                spacing: 10
                Label {
                    text: "AI Model Hub"
                    color: "#e8f6ff"
                    font.pixelSize: 20
                    font.bold: true
                }
                Label {
                    text: "Current: " + (client.currentModel ? client.currentModel : "—") +
                          "\nInstalled on your PC via Ollama — tap to switch (applies to new chats)."
                    color: "#7e93ad"
                    wrapMode: Text.Wrap
                    Layout.fillWidth: true
                }
                ListView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    spacing: 6
                    model: client.modelsList
                    delegate: ItemDelegate {
                        width: ListView.view.width
                        height: 48
                        contentItem: RowLayout {
                            spacing: 8
                            Label {
                                text: modelData === client.currentModel ? "● " : "○ "
                                color: modelData === client.currentModel ? "#34d399" : "#64748b"
                            }
                            Label {
                                text: modelData
                                color: "#e6edf3"
                                font.family: "Monospace"
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                                verticalAlignment: Text.AlignVCenter
                            }
                        }
                        background: Rectangle {
                            color: modelData === client.currentModel ? "#123a52" : "#0d1420"
                            radius: 10
                        }
                        onClicked: client.setModel(modelData)
                    }
                }
                Rectangle {
                    Layout.fillWidth: true
                    radius: 12
                    color: "#0d1420"
                    border.color: "#1e2a3a"
                    implicitHeight: routesCol.implicitHeight + 24
                    Column {
                        id: routesCol
                        anchors.fill: parent
                        anchors.margins: 12
                        spacing: 6
                        Label {
                            text: "ROUTE MODELS (AUTO-ROUTING)"
                            color: window.accent
                            font.pixelSize: 11
                            font.bold: true
                        }
                        Repeater {
                            model: client.routesList
                            Label {
                                text: (modelData.label ? modelData.label : "") + ":  " +
                                      (modelData.model ? modelData.model : "(not configured)")
                                color: modelData.available ? "#e6edf3" : "#64748b"
                                width: parent.width
                                wrapMode: Text.Wrap
                            }
                        }
                    }
                }
                Button {
                    text: "↻  Refresh models"
                    Layout.fillWidth: true
                    onClicked: client.refreshModels()
                }
            }
        }
    }

    Component {
        id: projectsPage
        Page {
            objectName: "projects"
            background: Rectangle { color: window.bg }
            onVisibleChanged: {
                if (visible)
                    client.listFiles();
            }
            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 14
                spacing: 10
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Button {
                        text: (client.browseRoot === "shared" ? "✓ " : "") + "Shared"
                        Layout.fillWidth: true
                        onClicked: client.setBrowseRoot("shared")
                    }
                    Button {
                        text: (client.browseRoot === "project" ? "✓ " : "") + "Project"
                        Layout.fillWidth: true
                        onClicked: client.setBrowseRoot("project")
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Button {
                        text: "⬆"
                        implicitWidth: 44
                        onClicked: client.goUpDir()
                    }
                    Label {
                        text: (client.browseRoot === "shared" ? "~/Downloads/Codebeat"
                                                              : "~/Desktop/projects/M1/codebeat") +
                              (client.browsePath ? "/" + client.browsePath : "")
                        color: "#7e93ad"
                        font.family: "Monospace"
                        font.pixelSize: 11
                        elide: Text.ElideMiddle
                        Layout.fillWidth: true
                    }
                }
                ListView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    spacing: 4
                    model: client.fileEntries
                    delegate: ItemDelegate {
                        width: ListView.view.width
                        height: 52
                        contentItem: RowLayout {
                            spacing: 10
                            Label {
                                text: modelData.isDir ? "📁" : "📄"
                                font.pixelSize: 18
                            }
                            Column {
                                Layout.fillWidth: true
                                Label {
                                    text: modelData.name
                                    color: "#e6edf3"
                                    elide: Text.ElideMiddle
                                    width: parent.width
                                }
                                Label {
                                    text: (modelData.isDir ? "Folder" : window.fmtBytes(modelData.size)) +
                                          "  •  " + (modelData.modified ? modelData.modified : "")
                                    color: "#64748b"
                                    font.pixelSize: 10
                                }
                            }
                        }
                        background: Rectangle {
                            color: "#0d1420"
                            radius: 10
                        }
                        onClicked: {
                            if (modelData.isDir)
                                client.openDir(modelData.name);
                            else
                                client.downloadFile(modelData.name);
                        }
                    }
                }
                Label {
                    text: "Tap a folder to open it, a file to download/view it."
                    color: "#64748b"
                    font.pixelSize: 11
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                }
            }
        }
    }

    Component {
        id: viewerPage
        Page {
            objectName: "viewer"
            background: Rectangle { color: window.bg }
            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 14
                spacing: 10
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Label {
                        text: client.fileViewerTitle
                        color: "#e8f6ff"
                        font.bold: true
                        font.pixelSize: 16
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }
                    Button {
                        text: "⧉ Copy"
                        onClicked: client.copyText(client.fileViewerText)
                    }
                }
                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    radius: 12
                    color: "#05070c"
                    border.color: "#1e2a3a"
                    ScrollView {
                        anchors.fill: parent
                        anchors.margins: 10
                        clip: true
                        Label {
                            text: client.fileViewerText
                            color: "#cbd5e1"
                            font.family: "Monospace"
                            font.pixelSize: 12
                            width: parent.width
                            wrapMode: Text.Wrap
                        }
                    }
                }
            }
        }
    }

    Connections {
        target: client
        function onConnectedChanged() {
            if (client.connected)
                gotoHome();
        }
        function onFileReady() {
            gotoSection(viewerPage, "viewer");
        }
    }
}
