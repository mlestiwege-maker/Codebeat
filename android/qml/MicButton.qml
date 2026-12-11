import QtQuick.Controls

RoundButton {
    text: "🎙"
    enabled: client.supportsAudio && !client.busy
    onClicked: client.recordAndTranscribe()
    ToolTip.text: "Voice input (6s)"
    ToolTip.visible: hovered
    ToolTip.delay: 600
}
