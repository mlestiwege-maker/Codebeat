import QtQuick.Controls

RoundButton {
    // Toggle recording: tap to start, tap again to stop + transcribe into
    // the composer (nothing is sent automatically).
    text: client.recording ? "⏹" : "🎙"
    enabled: client.supportsAudio && (!client.busy || client.recording)
    background: Rectangle {
        radius: 21
        color: client.recording ? "#7f1d1d" : "transparent"
        border.color: client.recording ? "#f87171" : "#1e3a52"
        border.width: 1
    }
    onClicked: client.recordAndTranscribe()
    ToolTip.text: client.recording ? "Stop & transcribe" : "Record a message, then send it yourself"
    ToolTip.visible: hovered
    ToolTip.delay: 600
}
