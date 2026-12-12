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
    readonly property color accent: "#22d3ee"

    // --- Stack navigation (settings -> home -> list -> chat) -----------
    function currentName() {
        return stack.currentItem ? stack.currentItem.objectName : "";
    }
    function gotoSettings() {
        while (stack.depth > 1)
            stack.pop();
    }
    function gotoHome() {
        while (stack.depth > 2)
            stack.pop();
        if (currentName() === "settings")
            stack.push(homePage);
    }
    function gotoList() {
        while (stack.depth > 3)
            stack.pop();
        if (currentName() === "settings")
            stack.push(homePage);
        if (currentName() === "home")
            stack.push(chatListPage);
    }
    function gotoChat() {
        if (currentName() === "settings")
            stack.push(homePage);
        if (currentName() === "home")
            stack.push(chatListPage);
        while (stack.depth > 3)
            stack.pop();
        if (currentName() !== "chat")
            stack.push(chatPage);
    }
    function lastAssistantText() {
        const msgs = client.messages;
        for (let i = msgs.length - 1; i >= 0; --i) {
            if (msgs[i].role === "assistant" && msgs[i].text)
                return msgs[i].text;
        }
        return "";
    }

    header: ToolBar {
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
            Label {
                text: "CODEBEAT"
                color: "#e8f6ff"
                font.pixelSize: 16
                font.bold: true
                Layout.fillWidth: true
            }
            Rectangle {
                radius: 6
                width: 10
                height: 10
                color: client.connected ? "#34d399" : "#64748b"
            }
        }
    }

    StackView {
        id: stack
        anchors.fill: parent
        initialItem: settingsPage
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

    // Find-my-phone ringing overlay (tap anywhere to stop)
    Rectangle {
        anchors.fill: parent
        z: 100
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
            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 20
                spacing: 14
                Label {
                    text: "Pair with your PC"
                    color: "#e8f6ff"
                    font.pixelSize: 20
                    font.bold: true
                }
                Label {
                    text: "On your PC, open Settings, then Phone Companion — it shows the address + token. Both devices must be on the same Wi-Fi."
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
                Item { Layout.fillHeight: true }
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
                ColumnLayout {
                    // availableWidth (viewport), NOT parent.width: inside a
                    // Flickable the latter grows to the content's implicit
                    // width and the page overflows off the right edge.
                    width: homeScroll.availableWidth - 28
                    x: 14
                    y: 14
                    spacing: 12

                    Label {
                        text: client.statusData.greeting ? client.statusData.greeting : "Codebeat"
                        color: "#e8f6ff"
                        font.pixelSize: 24
                        font.bold: true
                        wrapMode: Text.Wrap
                        Layout.fillWidth: true
                    }
                    Label {
                        text: client.statusData.briefing ? client.statusData.briefing : ""
                        color: "#7e93ad"
                        wrapMode: Text.Wrap
                        Layout.fillWidth: true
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
                        implicitHeight: remCol.implicitHeight + 24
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
                        height: Math.max(msgText.implicitHeight + 36, 44)
                        background: Rectangle { color: "transparent" }
                        contentItem: RowLayout {
                            anchors.fill: parent
                            anchors.margins: 10
                            Item { Layout.fillWidth: modelData.role === "user" }
                            Rectangle {
                                radius: 12
                                color: modelData.role === "user" ? "#123a52"
                                      : modelData.role === "system" ? "#3a2a12"
                                      : "#111826"
                                implicitWidth: msgText.implicitWidth + 20
                                implicitHeight: msgText.implicitHeight + 16
                                // Width from the unwrapped text width (capped),
                                // NOT from msgText.implicitWidth: with anchors
                                // + wrap that is circular and collapses bubbles
                                // to the longest word.
                                TextMetrics {
                                    id: tm
                                    text: modelData.text
                                    font: msgText.font
                                }
                                Text {
                                    id: msgText
                                    x: 10
                                    y: 8
                                    width: Math.min(tm.width, msgDelegate.width * 0.82 - 20)
                                    text: modelData.text
                                    color: modelData.role === "system" ? "#fbbf24" : "#e6edf3"
                                    wrapMode: Text.Wrap
                                    textFormat: Text.PlainText
                                }
                            }
                            Item { Layout.fillWidth: modelData.role !== "user" }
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
                RowLayout {
                    Layout.fillWidth: true
                    Layout.margins: 10
                    spacing: 8
                    TextField {
                        id: composer
                        Layout.fillWidth: true
                        placeholderText: "Ask me anything…"
                        text: client.composerText
                        onTextEdited: {
                            if (text !== client.composerText)
                                client.composerText = text;
                        }
                        onAccepted: sendBtn.clicked()
                        background: Rectangle {
                            color: "#0d1420"
                            radius: 22
                            border.color: "#00d8ff"
                            border.width: 1.2
                        }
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
                        onClicked: client.sendMessage(composer.text)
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

    Connections {
        target: client
        function onConnectedChanged() {
            if (client.connected)
                gotoHome();
        }
    }
}
