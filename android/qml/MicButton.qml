import QtQuick.Controls

RoundButton {
    // Toggle recording: tap to start, tap again to stop + transcribe into
    // the composer (nothing is sent automatically).
    // NOTE: no custom `background:` item here — a bound-background Rectangle
    // on RoundButton segfaults this Qt/Android build at startup (bisected).
    text: client.recording ? "⏹" : "🎙"
    enabled: client.supportsAudio && (!client.busy || client.recording)
    onClicked: client.recordAndTranscribe()
    ToolTip.text: client.recording ? "Stop & transcribe" : "Record a message, then send it yourself"
    ToolTip.visible: hovered
    ToolTip.delay: 600
}
