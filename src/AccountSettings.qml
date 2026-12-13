import QtQuick
import QtCore

Item {
    id: state
    required property var bridge
    property string owner: ""
    property string preferredServer: ""
    property var uploadServers: []
    property int serverTicket: 0
    Settings {
        id: uploads
        location: StandardPaths.writableLocation(StandardPaths.AppConfigLocation) + "/preferences.ini"
        category: "blossom"
    }
    function refreshServers() {
        if (!owner || !bridge || bridge.preview) return
        bridge.send({action: "uploadServers", owner, ticket: ++serverTicket, outbox: backend.profile.outbox || []})
    }
    function prefer(server) {
        if (!owner || (server && !uploadServers.includes(server))) return
        uploads.setValue(owner, server)
        preferredServer = server
    }
    property bool proofOfWork: true
    property int filters: 0
    property int revision: 0
    property bool syncing: false
    property string warning: ""
    readonly property string filterArg: filters ? String(filters) : ""
    property double lastRead: 0
    readonly property var local: ({showSensitive: backend.sensitive, proofOfWork, filters})

    function session(key) {
        retry.stop()
        ++revision
        ++serverTicket
        uploadServers = []
        preferredServer = key ? uploads.value(key, "") : ""
        owner = key
        proofOfWork = true
        filters = 0
        warning = ""
        syncing = false
        lastRead = 0
        if (!owner || !bridge || bridge.preview) return
        bridge.send({action: "localSettings", owner, revision, local})
        retry.restart()
    }
    function apply(values) {
        if (values.showSensitive !== undefined) backend.sensitive = values.showSensitive
        if (values.proofOfWork !== undefined) proofOfWork = values.proofOfWork
        if (values.filters !== undefined && filters !== values.filters) {
            filters = values.filters
            backend.setNotificationFilter(filterArg)
        }
    }
    function edit(changes) {
        if (!owner) return
        ++revision
        apply(changes)
        warning = ""
        retry.stop()
        request(changes)
    }
    function refresh(force = false) {
        if (!owner || syncing || (!force && Date.now() - lastRead < 60000)) return
        request(null)
    }
    function request(changes) {
        if (!owner || !bridge || bridge.preview) return
        syncing = true
        lastRead = Date.now()
        bridge.send({action: "settings", owner, local, revision, changes, outbox: backend.profile.outbox || []})
    }
    Timer { id: retry; interval: 1800; onTriggered: state.refresh() }
    Connections {
        target: state.bridge
        ignoreUnknownSignals: true
        function onResult(data) {
            if (data.uploadServers && data.owner === state.owner && data.ticket === state.serverTicket)
                state.uploadServers = data.uploadServers
            if (!data.settings || data.owner !== state.owner || data.revision !== state.revision) return
            state.syncing = false
            state.apply(data.settings)
            state.warning = data.settings.warning || ""
        }
    }
}
