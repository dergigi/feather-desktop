// Adapted from Feather's WalletQrScanner and WalletUi (MIT, Gigi).
pragma ComponentBehavior: Bound
import QtCore
import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtMultimedia

Item {
    id: scanner
    required property bool available
    readonly property bool foregroundWindow: !!Window.window?.active
    required property bool preview
    signal filled(string link)
    signal warning(string message)
    property bool readingFile: false
    readonly property bool scanning: readingFile || chooser.visible || viewer.visible
    readonly property bool ready: available && !scanning

    function startCamera() {
        if (!ready) return
        warning("")
        viewer.open()
        if (!preview && permission.status === Qt.PermissionStatus.Undetermined) permission.request()
    }
    function chooseImage() {
        if (!ready) return
        warning("")
        chooser.open()
    }
    function readImage(file) {
        if (!available) return
        readingFile = true
        walletQr.image(file)
    }
    function stop() {
        walletQr.cancel()
        readingFile = false
        if (chooser.visible) chooser.close()
        if (viewer.visible) viewer.close()
    }
    onAvailableChanged: if (!available) stop()
    Shortcut { sequence: "Ctrl+R"; enabled: scanner.ready; onActivated: scanner.startCamera() }
    Shortcut { sequence: "Ctrl+O"; enabled: scanner.ready; onActivated: scanner.chooseImage() }
    Connections {
        target: walletQr
        function onScanned(link) {
            if (!scanner.available || !scanner.scanning) return
            scanner.stop()
            scanner.filled(link)
        }
        function onFailed(message) {
            if (!scanner.available || !scanner.scanning) return
            scanner.stop()
            scanner.warning(message)
        }
    }
    FileDialog {
        id: chooser
        title: qsTr("Open wallet QR image")
        fileMode: FileDialog.OpenFile
        nameFilters: [qsTr("QR images (*.png *.jpg *.jpeg *.webp)")]
        onAccepted: scanner.readImage(selectedFile)
    }
    CameraPermission { id: permission }

    Popup {
        id: viewer
        parent: Overlay.overlay
        width: parent?.width || 0
        height: parent?.height || 0
        padding: 0
        modal: true
        focus: true
        closePolicy: Popup.CloseOnEscape
        background: Rectangle { color: "black" }
        readonly property bool foreground: scanner.available && opened && scanner.foregroundWindow
        onForegroundChanged: if (!foreground) walletQr.cancel()
        onAboutToHide: walletQr.cancel()
        contentItem: Item {
            Loader {
                anchors.fill: parent
                active: !scanner.preview && viewer.foreground && permission.status === Qt.PermissionStatus.Granted
                sourceComponent: Item {
                    id: live
                    MediaDevices { id: devices }
                    property int index: 0
                    readonly property bool present: index < devices.videoInputs.length
                    CaptureSession {
                        camera: Camera {
                            id: capture
                            cameraDevice: live.present ? devices.videoInputs[live.index] : devices.defaultVideoInput
                            active: live.present && viewer.foreground
                        }
                        videoOutput: video
                    }
                    VideoOutput { id: video; anchors.fill: parent; fillMode: VideoOutput.PreserveAspectFit }
                    Timer {
                        running: viewer.foreground && capture.active
                        repeat: true
                        interval: 200
                        onTriggered: walletQr.sample(video.videoSink)
                    }
                    Label {
                        visible: !live.present || capture.error !== Camera.NoError
                        anchors.centerIn: parent
                        width: parent.width - 44
                        wrapMode: Text.Wrap
                        horizontalAlignment: Text.AlignHCenter
                        color: "white"
                        text: qsTr("Couldn’t open the camera. Press Esc and use Ctrl+O to open a QR image.")
                    }
                    Button {
                        id: switchCamera
                        visible: devices.videoInputs.length > 1
                        Shortcut {
                            enabled: switchCamera.visible && viewer.foreground
                            sequence: "C"
                            onActivated: switchCamera.click()
                        }
                        ToolTip.text: "C"
                        ToolTip.visible: hovered
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: 20
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: qsTr("Switch camera")
                        onClicked: {
                            walletQr.cancel()
                            live.index = (live.index + 1) % devices.videoInputs.length
                        }
                    }
                }
            }
            Label {
                anchors.centerIn: parent
                width: parent.width - 44
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                color: "white"
                visible: scanner.preview || !viewer.foreground || permission.status !== Qt.PermissionStatus.Granted
                text: scanner.preview || !viewer.foreground ? qsTr("Camera paused")
                    : qsTr("Allow camera access to scan a wallet QR code, or press Esc and use Ctrl+O to open an image.")
            }
            ToolButton {
                x: 16
                y: 16
                icon.source: "qrc:/icons/close.svg"
                icon.color: "white"
                Accessible.name: qsTr("Close QR scanner")
                background: Rectangle { color: "#99000000"; radius: height / 2 }
                onClicked: viewer.close()
            }
        }
    }
}
