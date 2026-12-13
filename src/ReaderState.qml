import QtQuick

// Every visible column has its own route and loading state.
QtObject {
    required property var view
    required property int rows
    readonly property string mode: view.mode
    readonly property var profile: view.profile
    readonly property bool local: mode === "saved" || mode === "search"
    readonly property int connected: profile.connectedRelays || 0
    readonly property bool filtered: !!profile.filteredPage
    readonly property bool loading: !!profile.loadingFeed || !!profile.restoring || !!profile.statusPending
    readonly property string problem: profile.cacheProblem || ""
    readonly property string gap: profile.statusGap || ""
    readonly property bool missing: !loading && (gap === "missing" || (mode === "thread" && !rows))
    readonly property bool hidden: filtered || gap === "hidden"
    readonly property bool offline: connected === 0 && !local
    readonly property string heading: problem ? qsTr("Timeline cache error")
        : hidden ? qsTr("Notes hidden")
        : missing ? qsTr("Post unavailable")
        : loading ? qsTr("Loading notes")
        : offline ? qsTr("Offline")
        : !rows ? qsTr("No notes yet") : qsTr("Reader status")
    readonly property string glyph: problem ? "warning" : hidden ? "muted-person" : "info"
}
