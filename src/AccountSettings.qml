import QtQuick

Item {
    id: state
    required property var bridge
    property string owner: ""
    property bool proofOfWork: true
    property int filters: 0
    property int revision: 0
    property bool syncing: false
    property string warning: ""
    readonly property string filterArg: filters ? String(filters) : ""
    property double lastRead: 0
    property var pending: ({})
    readonly property var local: ({showSensitive: backend.sensitive, proofOfWork, filters})

    function session(key) {
        retry.stop()
        publish.stop()
        ++revision
        owner = key
        proofOfWork = true
        filters = 0
        warning = ""
        syncing = false
        pending = ({})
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
            if (backend.mode === "notifications") backend.visit("notifications", filterArg)
        }
    }
    function edit(changes) {
        if (!owner) return
        ++revision
        apply(changes)
        pending = Object.assign({}, pending, changes)
        warning = ""
        retry.stop()
        publish.restart()
    }
    function refresh(force = false) {
        if (!owner || syncing || publish.running || (!force && Date.now() - lastRead < 60000)) return
        request(null)
    }
    function flush() {
        if (!Object.keys(pending).length) return
        publish.stop()
        request(pending)
        pending = ({})
    }
    function request(changes) {
        if (!owner || !bridge || bridge.preview) return
        syncing = true
        lastRead = Date.now()
        bridge.send({action: "settings", owner, local, revision, changes, outbox: backend.profile.outbox || []})
    }
    Timer { id: retry; interval: 1800; onTriggered: state.refresh() }
    Timer { id: publish; interval: 550; onTriggered: state.flush() }
    Connections {
        target: state.bridge
        ignoreUnknownSignals: true
        function onResult(data) {
            if (!data.settings || data.owner !== state.owner || data.revision !== state.revision) return
            state.syncing = false
            state.apply(data.settings)
            state.warning = data.settings.warning || ""
        }
    }
}
