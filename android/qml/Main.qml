import QtQuick
import QtQuick.Controls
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

    // --- Stack navigation (settings -> list -> chat) -------------------
    function currentName() {
        return stack.currentItem ? stack.currentItem.objectName : "";
    }
    function gotoSettings() {
        while (stack.depth > 1)
            stack.pop();
    }
    function gotoList() {
        while (stack.depth > 2)
            stack.pop();
        if (currentName() === "settings")
            stack.push(chatListPage);
    }
    function gotoChat() {
        if (currentName() === "settings")
            stack.push(chatListPage);
        while (stack.depth > 2)
            stack.pop();
        if (currentName() !== "chat")
            stack.push(chatPage);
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
                    text: "On your PC: Settings ▸ Phone Companion shows the address + token. Both devices must be on the same Wi-Fi."
                    color: "#7e93ad"
                    wrapMode: Text.Wrap
                    Layout.fillWidth: true
                }
                Label { text: "PC address"; color: "#7e93ad" }
                TextField {
                    id: pcField
                    Layout.fillWidth: true
                    placeholderText: "192.168.1.50:8765"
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
                    placeholderText: "paste token from PC Settings"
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
                    text: client.statusText
                    color: client.connected ? "#34d399" : "#fbbf24"
                    wrapMode: Text.Wrap
                    Layout.fillWidth: true
                }
                Button {
                    text: "Open chats"
                    visible: client.connected
                    Layout.fillWidth: true
                    onClicked: gotoList()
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
                gotoList();
        }
    }
}
