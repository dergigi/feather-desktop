pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The dialog outlives the row that opened it. Capture a single snapshot so
// arriving notes and relay reconnects cannot change a selection or a copy.
Popup {
    id: sheet
    required property string page
    required property int rows
    required property color ink
    required property color muted
    required property color accent
    required property color surface
    signal refresh()
    signal draftReport(string details)
    property bool crash: false
    property string title: ""
    property string captured: ""
    property bool copied: false
    property bool retry: false

    readonly property bool local: backend.mode === "saved" || backend.mode === "search"
    readonly property int connected: backend.profile.connectedRelays || 0
    readonly property bool filtered: !!backend.profile.filteredPage
    readonly property bool loading: !!backend.profile.loadingFeed || !!backend.profile.restoring || !!backend.profile.statusPending
    readonly property string problem: backend.profile.cacheProblem || ""
    readonly property string gap: backend.profile.statusGap || ""
    readonly property bool missing: !loading && (gap === "missing" || (backend.mode === "thread" && !rows))
    readonly property bool hidden: filtered || gap === "hidden"
    readonly property bool offline: connected === 0 && !local
    readonly property string heading: problem ? qsTr("Timeline cache error")
        : hidden ? qsTr("Notes hidden")
        : missing ? qsTr("Post unavailable")
        : loading ? qsTr("Loading notes")
        : offline ? qsTr("Offline")
        : !rows ? qsTr("No notes yet") : qsTr("Reader status")
    readonly property string glyph: problem ? "warning" : hidden ? "muted-person" : "info"
    // Only an explicit dismissal should discard the crash record.
    function defer() {
        crash = false
        close()
    }
    function showCrash(details) {
        crash = true
        title = qsTr("Feather stopped unexpectedly")
        captured = details
        copied = false
        retry = false
        open()
    }
    function show() {
        if (!backend.loggedIn || visible) return
        title = heading
        copied = false
        retry = !local && !hidden && !problem
        let reason
        if (problem) reason = problem + " " + qsTr("Feather has paused writes to this cache until the next sign-in.")
        else if (hidden) reason = qsTr("Your mute list or content settings hide the notes in this view.")
        else if (missing) reason = qsTr("Feather couldn’t find this post in the cache or on the relays it checked. Another relay may have a copy. This doesn’t mean the author deleted it.")
        else if (loading) reason = qsTr("Feather is still loading this view.")
        else if (offline) reason = rows ? qsTr("No reader relays are connected. You can still read cached notes.")
            : qsTr("No reader relays are connected and there are no cached notes in this view.")
        else if (!rows && backend.mode === "saved") reason = qsTr("You haven’t saved any notes on this device.")
        else if (!rows && backend.mode === "search") reason = qsTr("No cached notes match this search.")
        else if (!rows && backend.profile.isProfile) reason = qsTr("No visible notes have arrived for this profile tab.")
        else if (!rows) reason = qsTr("No visible notes have arrived for this view.")
        else reason = qsTr("No reader error was reported.")
        const lines = [reason, "", "Feather Desktop " + Qt.application.version, qsTr("View: %1").arg(page)]
        const target = backend.profile.statusTarget
        if (target) lines.push(qsTr("Target: %1").arg(target.replace(/[\u0000-\u001f\u007f-\u009f\u2028-\u202e\u2066-\u2069]/g, "")))
        lines.push(qsTr("Connected reader relays: %1").arg(connected), qsTr("Account: signed in"))
        if (retry) lines.push("", qsTr("Press Ctrl+R to refresh."))
        captured = lines.join("\n")
        open()
    }
    function copy() {
        if (!backend.loggedIn || !captured) return
        backend.copySelection(captured)
        copied = true
    }
    function reload() {
        close()
        refresh()
    }
    onClosed: {
        if (crash && backend.loggedIn) crashNotice.dismiss()
        crash = false
        captured = ""
        title = ""
        record.deselect()
        record.cursorPosition = 0
        scroll.ScrollBar.vertical.position = 0
    }
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(484, parent.width - 32)
    height: Math.min(body.implicitHeight + 2 * padding, parent.height - 32)
    padding: 22
    modal: true
    focus: true
    Overlay.modal: Rectangle { color: "#85000000" }
    background: Rectangle { color: sheet.surface; radius: 22 }
    Shortcut { sequence: "Y"; enabled: sheet.visible; autoRepeat: false; onActivated: sheet.copy() }
    Shortcut { sequence: "Ctrl+R"; enabled: sheet.visible && sheet.retry; autoRepeat: false; onActivated: sheet.reload() }
    contentItem: ColumnLayout {
        id: body
        spacing: 16
        Label {
            Layout.fillWidth: true
            color: sheet.ink
            text: sheet.title
            font.pixelSize: 20
            font.weight: Font.Medium
            wrapMode: Text.Wrap
        }
        ScrollView {
            id: scroll
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredHeight: Math.min(380, record.implicitHeight)
            contentWidth: availableWidth
            clip: true
            TextArea {
                id: record
                text: sheet.captured
                readOnly: true
                selectByMouse: true
                textFormat: TextEdit.PlainText
                wrapMode: TextEdit.Wrap
                color: sheet.ink
                font.pixelSize: 15
                padding: 0
                background: null
            }
        }
        RowLayout {
            Layout.fillWidth: true
            StatusButton { glyph: "close"; hint: qsTr("Close details"); onClicked: sheet.close() }
            Item { Layout.fillWidth: true }
            Label { visible: sheet.copied; text: qsTr("Copied"); color: sheet.muted }
            StatusButton {
                visible: sheet.crash
                glyph: "bug-report"
                hint: qsTr("Draft a bug report")
                onClicked: {
                    const details = sheet.captured
                    sheet.defer()
                    sheet.draftReport(details)
                }
            }
            StatusButton { visible: sheet.retry; glyph: "sync"; hint: qsTr("Refresh (Ctrl+R)"); onClicked: sheet.reload() }
            StatusButton { glyph: "copy"; hint: qsTr("Copy details (Y)"); onClicked: sheet.copy() }
        }
    }
    component StatusButton: ToolButton {
        required property string glyph
        required property string hint
        icon.source: "qrc:/icons/" + glyph + ".svg"
        icon.color: hovered || visualFocus ? sheet.accent : sheet.muted
        Accessible.name: hint
        ToolTip.text: hint
        ToolTip.visible: hovered || visualFocus
        ToolTip.delay: 400
    }
}
