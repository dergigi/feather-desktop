import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import QtQuick.Effects

ApplicationWindow {
    id: win
    width: 900
    height: 840
    minimumWidth: 420
    minimumHeight: 420
    visible: true
    title: "Feather"
    color: theme.light ? "#ffffff" : "#10171c"
    readonly property color ink: theme.light ? "#293945" : "#e5edf2"
    readonly property color blue: theme.light ? "#2479a9" : "#79c4f2"
    readonly property color muted: theme.light ? "#647582" : "#a8bac6"
    readonly property color wash: theme.light ? "#f0f9ff" : "#172d3a"
    readonly property color panel: theme.light ? "#f5fafd" : "#18232b"
    readonly property real unit: Math.max(14, font.pixelSize * 1.15)
    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: blue
    Material.foreground: ink
    Material.background: color

    readonly property bool rtl: Qt.application.layoutDirection === Qt.RightToLeft
    readonly property bool quiet: !account.active && !search.visible && !help.visible && !gallery.visible
    readonly property bool reading: quiet && backend.loggedIn
    readonly property var current: list.currentItem ? backend.get(list.currentIndex) : ({})
    readonly property bool picked: reading && !!current.id
    property var history: []
    property var restore: null
    property string picture: ""
    property bool keyboard: false

    function position() {
        let i = list.indexAt(10, list.contentY + 1)
        if (i < 0) i = list.currentIndex
        const first = list.itemAtIndex(i)
        return {page: backend.mode, arg: backend.target, id: current.id || "", first: first ? backend.get(i).id || "" : "",
                offset: first ? list.contentY - first.y : 0, top: list.atYBeginning}
    }
    function go(page, arg = "") {
        if (!backend.loggedIn || (page === "search" && (!arg.trim() || /nsec1/i.test(arg)))) return
        if (page === backend.mode && arg === backend.target) { jump(0); return }
        history = history.slice(-23).concat([position()])
        restore = {id: page === "thread" ? arg : "", top: page !== "thread"}
        backend.visit(page, arg)
    }
    function back() {
        if (!history.length) return
        restore = history[history.length - 1]
        history = history.slice(0, -1)
        backend.visit(restore.page, restore.arg)
    }
    function jump(i) {
        if (!list.count) return
        keyboard = true
        list.currentIndex = Math.max(0, Math.min(i, list.count-1))
        list.positionViewAtIndex(list.currentIndex, ListView.Contain)
        if (i === 0) list.positionViewAtBeginning()
        if (i >= list.count-6) backend.more()
    }
    function scroll(direction) {
        const y = list.contentY + direction * list.height * 0.85
        list.contentY = Math.max(list.originY, Math.min(list.originY + list.contentHeight - list.height, y))
        list.forceLayout()
        const i = list.indexAt(10, list.contentY + 20)
        if (i >= 0) list.currentIndex = i
    }
    function openPhoto(url) {
        if (url) { picture = url; gallery.open() }
    }
    function copy(id, profile) {
        backend.copy(id, profile)
        copied.restart()
    }
    function stamp(seconds) {
        const lang = translator.language
        const diff = (Date.now()/1000 - seconds)
        if (diff < 60) return qsTr("now")
        if (diff < 3600) return qsTr("%1m").arg(Math.floor(diff/60))
        if (diff < 86400) return qsTr("%1h").arg(Math.floor(diff/3600))
        return new Date(seconds*1000).toLocaleDateString(Qt.locale(), "d MMM")
    }

    Connections {
        target: backend
        function onBeforeUpdate() {
            if (!win.restore) win.restore = win.position()
        }
        function onUpdated() {
            const saved = win.restore || {}
            win.restore = null
            list.forceLayout()
            const i = backend.locate(saved.id || "")
            list.currentIndex = list.count ? Math.max(0, i) : -1
            const first = backend.locate(saved.first || "")
            if (saved.top || !list.count) list.positionViewAtBeginning()
            else {
                const anchor = first >= 0 ? first : Math.max(0, i)
                list.positionViewAtIndex(anchor, ListView.Beginning)
                list.forceLayout()
                const cell = list.itemAtIndex(anchor)
                if (cell && first >= 0) list.contentY = cell.y + saved.offset
                list.returnToBounds()
            }
        }
    }

    Account {
        id: account
        objectName: "account"
        onPubkeyChanged: {
            win.history = []
            win.restore = null
            gallery.close()
            win.picture = ""
            if (pubkey) backend.login(pubkey)
            else backend.logout()
        }
        onViewProfile: key => win.go("profile", key)
        onViewFollows: key => win.go("home")
    }

    component Key: Shortcut { enabled: win.reading }
    component NoteKey: Shortcut { enabled: win.picked }
    Shortcut { sequence: "Q"; enabled: win.quiet; onActivated: Qt.quit() }
    Shortcut { sequence: "A"; enabled: win.quiet; onActivated: account.showAccount() }
    Shortcut { sequence: "Return"; enabled: win.quiet && !backend.loggedIn; onActivated: account.showAccount() }
    Shortcut { sequence: "?"; enabled: !account.active && !search.visible && !gallery.visible; onActivated: help.visible ? help.close() : help.open() }
    Key { sequence: "J"; onActivated: jump(list.currentIndex+1) }
    Key { sequence: "K"; onActivated: jump(list.currentIndex-1) }
    Key { sequence: "Down"; onActivated: jump(list.currentIndex+1) }
    Key { sequence: "Up"; onActivated: jump(list.currentIndex-1) }
    Key { sequence: "G"; onActivated: jump(0) }
    Key { sequence: "Shift+G"; onActivated: jump(list.count-1) }
    Key { sequence: "Space"; onActivated: scroll(1) }
    Key { sequence: "Shift+Space"; onActivated: scroll(-1) }
    Key { sequence: "PgDown"; onActivated: scroll(1) }
    Key { sequence: "PgUp"; onActivated: scroll(-1) }
    Key { sequence: "Escape"; onActivated: back() }
    Key { sequence: "H"; onActivated: back() }
    Key { sequence: "Left"; onActivated: back() }
    Key { sequence: "Backspace"; onActivated: back() }
    Key { sequence: "/"; onActivated: search.open() }
    Key { sequence: "Ctrl+F"; onActivated: search.open() }
    Key { sequence: "1"; onActivated: go("home") }
    Key { sequence: "2"; onActivated: go("photos") }
    Key { sequence: "3"; onActivated: go("notifications") }
    Key { sequence: "4"; onActivated: go("saved") }
    Key { sequence: "Ctrl+R"; onActivated: backend.visit(backend.mode, backend.target) }
    Key { sequence: "N"; onActivated: account.compose() }
    NoteKey { sequence: "L"; onActivated: go("thread", current.id) }
    NoteKey { sequence: "Right"; onActivated: go("thread", current.id) }
    NoteKey { sequence: "Return"; onActivated: go("thread", current.id) }
    NoteKey { sequence: "O"; onActivated: if (current.quotes?.length) go("thread", current.quotes[0].id) }
    NoteKey { sequence: "P"; onActivated: go("profile", current.author) }
    NoteKey { sequence: "R"; onActivated: account.reply(current) }
    NoteKey { sequence: "V"; onActivated: account.react(current) }
    NoteKey { sequence: "Z"; onActivated: account.zap(current) }
    NoteKey { sequence: "M"; onActivated: openPhoto(current.photo) }
    NoteKey { sequence: "B"; onActivated: backend.bookmark(current.id) }
    NoteKey { sequence: "Y"; onActivated: copy(current.id, false) }
    NoteKey { sequence: "Shift+Y"; onActivated: copy(current.author, true) }

    component IconButton: ToolButton {
        id: control
        required property string glyph
        required property string hint
        property bool selected: false
        property color tint: selected || hovered ? win.blue : win.muted
        implicitWidth: 44
        implicitHeight: 44
        focusPolicy: Qt.NoFocus
        Accessible.name: hint
        ToolTip.text: hint
        ToolTip.delay: 450
        ToolTip.visible: hovered
        icon.source: "qrc:/icons/" + glyph + ".svg"
        icon.width: 21
        icon.height: 21
        icon.color: tint
        background: Rectangle {
            radius: height/2
            color: control.hovered || control.selected ? win.wash : "transparent"
        }
    }
    component Avatar: Rectangle {
        id: avatar
        required property var person
        width: 38
        height: width
        radius: width/2
        color: win.wash
        Text {
            anchors.centerIn: parent
            font.pixelSize: avatar.width * 0.42
            color: win.blue
            textFormat: Text.PlainText
            text: (avatar.person.name || "").slice(0,1).toUpperCase()
        }
        Image {
            anchors.fill: parent
            source: backend.imageSource(avatar.person.avatar || "")
            asynchronous: true
            sourceSize: Qt.size(96,96)
            fillMode: Image.PreserveAspectCrop
            layer.enabled: status === Image.Ready
            layer.effect: MultiEffect {
                maskEnabled: true
                maskSource: mask
                maskThresholdMin: 0.5
                maskSpreadAtMin: 1
            }
        }
        Rectangle { id: mask; anchors.fill: parent; radius: width/2; layer.enabled: true; visible: false }
    }

    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: win.rtl
        LayoutMirroring.childrenInherit: true
        Column {
            anchors.centerIn: parent
            visible: !backend.loggedIn
            spacing: 28
            Image {
                anchors.horizontalCenter: parent.horizontalCenter
                source: "qrc:/feather-desktop.svg"
                sourceSize: Qt.size(104,104)
            }
            Button {
                objectName: "signin"
                anchors.horizontalCenter: parent.horizontalCenter
                icon.source: "qrc:/icons/login.svg"
                icon.color: win.blue
                text: qsTr("Connect your signer")
                flat: true
                Material.foreground: win.blue
                font.capitalization: Font.MixedCase
                onClicked: account.showAccount()
            }
        }
        Item {
            id: page
            visible: backend.loggedIn
            width: Math.min(parent.width - 16, 704)
            anchors.horizontalCenter: parent.horizontalCenter
            height: parent.height
            Item {
                id: bar
                width: parent.width
                height: 76
                Image {
                    visible: !win.history.length
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.left: parent.left
                    anchors.leftMargin: 8
                    source: "qrc:/feather-desktop.svg"
                    sourceSize: Qt.size(42,42)
                }
                IconButton {
                    anchors.verticalCenter: parent.verticalCenter
                    visible: !!win.history.length
                    glyph: "back"; hint: qsTr("Back"); tint: win.blue
                    onClicked: win.back()
                }
                Rectangle {
                    anchors.centerIn: parent
                    height: 48
                    width: tabs.width + 8
                    radius: height/2
                    color: win.panel
                    Row {
                        id: tabs
                        anchors.centerIn: parent
                        IconButton { glyph: "search"; hint: qsTr("Search"); selected: backend.mode === "search"; onClicked: search.open() }
                        IconButton { glyph: "bell"; hint: qsTr("Mentions"); selected: backend.mode === "notifications"; onClicked: go("notifications") }
                        IconButton { glyph: "birdhouse"; hint: qsTr("Home"); selected: backend.mode === "home"; onClicked: go("home") }
                        IconButton { glyph: "photo"; hint: qsTr("Photos"); selected: backend.mode === "photos"; onClicked: go("photos") }
                        IconButton { glyph: "bookmark"; hint: qsTr("Saved"); selected: backend.mode === "saved"; onClicked: go("saved") }
                    }
                }
                Row {
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    IconButton { glyph: "help"; hint: qsTr("Keyboard shortcuts"); visible: page.width > 440; onClicked: help.open() }
                    IconButton { glyph: "person"; hint: qsTr("Account"); tint: win.blue; onClicked: account.showAccount() }
                }
            }

            ListView {
                id: list
                anchors.bottomMargin: win.width >= page.width + 140 ? 0 : 68
                objectName: "feed"
                anchors.fill: parent
                anchors.topMargin: bar.height
                clip: true
                model: backend
                cacheBuffer: 0
                displayMarginBeginning: 160
                displayMarginEnd: 200
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar {}
                onMovementStarted: win.keyboard = false
                onContentYChanged: if (moving && atYEnd) backend.more()
                onMovementEnded: {
                    const i = indexAt(10, contentY+40)
                    if (i >= 0) currentIndex = i
                    if (atYEnd) backend.more()
                }
                header: Column {
                    width: list.width - 44
                    x: 22
                    visible: backend.mode === "profile" || backend.mode === "search"
                    height: visible ? implicitHeight : 0
                    spacing: 10
                    Avatar { visible: backend.mode === "profile"; person: backend.profile; width: 64 }
                    Text {
                        width: parent.width
                        font.pixelSize: win.unit * 1.3
                        font.weight: Font.DemiBold
                        color: win.ink
                        elide: Text.ElideRight
                        textFormat: Text.PlainText
                        text: backend.mode === "profile" ? backend.profile.name || "" : backend.target
                    }
                    Text {
                        width: parent.width
                        visible: backend.mode === "profile"
                        color: win.muted
                        font.pixelSize: win.unit
                        wrapMode: Text.Wrap
                        textFormat: Text.PlainText
                        text: backend.profile.about || ""
                    }
                    Item { width: 1; height: 18 }
                }
                delegate: Item {
                    id: cell
                    required property int index
                    required property var note
                    readonly property bool focusNote: backend.mode === "thread" && backend.target === note.id
                    readonly property bool branch: backend.mode === "thread" && !focusNote
                    width: list.width
                    height: content.height + 32
                    Rectangle {
                        width: 3
                        height: parent.height - 44
                        anchors.verticalCenter: parent.verticalCenter
                        color: win.blue
                        radius: 1
                        visible: cell.ListView.isCurrentItem && win.keyboard
                    }
                    Rectangle {
                        visible: backend.mode === "thread" && cell.index > 0
                        x: 40
                        y: -16
                        width: 2
                        height: 32
                        color: win.wash
                    }
                    MouseArea {
                        anchors.fill: parent
                        onClicked: {
                            list.currentIndex = cell.index
                            win.go("thread", cell.note.id)
                        }
                    }
                    Column {
                        id: content
                        x: 22
                        y: 16
                        width: parent.width - 44
                        spacing: 11
                        Row {
                            visible: !!cell.note.reposter
                            spacing: 8
                            IconButton {
                                glyph: "repost"
                                hint: cell.note.reposter || ""
                                width: 22
                                height: 22
                                padding: 2
                                onClicked: win.go("profile", cell.note.reposterKey)
                            }
                            Text {
                                text: cell.note.reposter || ""
                                textFormat: Text.PlainText
                                color: win.muted
                                font.pixelSize: win.unit * 0.86
                                width: content.width - 32
                                elide: Text.ElideRight
                                TapHandler { onTapped: win.go("profile", cell.note.reposterKey) }
                            }
                        }
                        RowLayout {
                            width: parent.width
                            spacing: 12
                            Avatar {
                                person: cell.note
                                TapHandler { onTapped: win.go("profile", cell.note.author) }
                            }
                            Text {
                                Layout.fillWidth: true
                                text: cell.note.name
                                textFormat: Text.PlainText
                                elide: Text.ElideRight
                                font.pixelSize: win.unit * 0.94
                                font.weight: Font.DemiBold
                                color: win.ink
                                TapHandler { onTapped: win.go("profile", cell.note.author) }
                            }
                            Text {
                                text: win.stamp(cell.note.time)
                                color: win.muted
                                font.pixelSize: win.unit * 0.82
                            }
                        }
                        TextEdit {
                            id: body
                            x: cell.branch ? 50 : 0
                            width: parent.width - x
                            readOnly: true
                            selectByMouse: true
                            activeFocusOnTab: false
                            wrapMode: TextEdit.Wrap
                            color: win.ink
                            selectionColor: win.blue
                            selectedTextColor: win.color
                            textFormat: TextEdit.RichText
                            onLinkActivated: link => {
                                if (link.startsWith("https://")) Qt.openUrlExternally(link)
                                else win.go("search", link)
                            }
                            TapHandler {
                                onTapped: point => {
                                    if (!body.linkAt(point.position.x, point.position.y) && !body.selectedText) {
                                        list.currentIndex = cell.index
                                        win.go("thread", cell.note.id)
                                    }
                                }
                            }
                            font.pixelSize: win.unit * (cell.focusNote ? 1.16 : 1)
                            text: {
                                let s = cell.note.text
                                if (media.height > 0) s = s.replace(cell.note.photo, "").trim()
                                if (!cell.focusNote && s.length > 720) s = s.slice(0,720) + "…"
                                for (const quote of cell.note.quotes || []) s = s.replace(quote.token, "").trim()
                                return backend.format(s, win.blue, cell.note.mentions || {})
                            }
                            visible: !!text
                        }
                        Repeater {
                            model: cell.note.quotes || []
                            delegate: Rectangle {
                                id: preview
                                required property var modelData
                                x: body.x
                                width: body.width
                                height: excerpt.implicitHeight + 28
                                color: win.wash
                                radius: 16
                                Accessible.role: Accessible.Button
                                Accessible.name: modelData.name + " " + modelData.text
                                TapHandler { onTapped: win.go("thread", preview.modelData.id) }
                                Column {
                                    id: excerpt
                                    x: 16; y: 14
                                    width: parent.width - 32
                                    spacing: 6
                                    Text {
                                        width: parent.width
                                        textFormat: Text.PlainText
                                        text: preview.modelData.name
                                        color: win.muted
                                        font.weight: Font.DemiBold
                                        elide: Text.ElideRight
                                    }
                                    Text {
                                        width: parent.width
                                        textFormat: Text.PlainText
                                        text: preview.modelData.text
                                        wrapMode: Text.Wrap
                                        color: win.ink
                                        font.pixelSize: win.unit
                                        maximumLineCount: 5
                                        elide: Text.ElideRight
                                    }
                                }
                            }
                        }
                        Image {
                            id: media
                            x: body.x
                            width: body.width
                            height: status === Image.Ready && implicitWidth > 1 ? Math.min(380, width * implicitHeight/implicitWidth) : 0
                            visible: height > 0
                            source: backend.imageSource(cell.note.photo)
                            asynchronous: true
                            sourceSize: Qt.size(1200, 900)
                            fillMode: Image.PreserveAspectFit
                            horizontalAlignment: Image.AlignLeft
                            TapHandler { onTapped: win.openPhoto(cell.note.photo) }
                        }
                        RowLayout {
                            x: body.x - 12
                            width: body.width + 24
                            spacing: 2
                            IconButton { glyph: "chat"; hint: qsTr("Reply"); onClicked: account.reply(cell.note) }
                            Text { text: cell.note.replies || ""; color: win.muted }
                            Item { Layout.fillWidth: true }
                            IconButton { glyph: "copy"; hint: qsTr("Copy note link"); onClicked: win.copy(cell.note.id, false) }
                            Item { Layout.fillWidth: true }
                            IconButton { glyph: "bookmark"; hint: qsTr("Save locally"); selected: cell.note.saved; onClicked: backend.bookmark(cell.note.id) }
                            Item { Layout.fillWidth: true }
                            IconButton { glyph: "heart"; hint: qsTr("React"); onClicked: account.react(cell.note) }
                            Text { text: cell.note.reactions || ""; color: win.muted }
                            Item { Layout.fillWidth: true }
                            IconButton { glyph: "bolt"; hint: qsTr("Zap"); onClicked: account.zap(cell.note) }
                        }
                    }
                }
                footer: Item { width: list.width; height: 72 }
            }
            Text {
                anchors.centerIn: parent
                visible: list.count === 0
                text: backend.cacheError ? qsTr("Couldn’t open the local cache") : backend.mode === "saved" ? qsTr("No saved notes")
                      : backend.mode === "search" ? qsTr("No matches") : backend.online ? qsTr("No notes yet") : qsTr("Offline")
                color: win.muted
            }
            IconButton {
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.rightMargin: win.width >= page.width + 140 ? -62 : 8
                anchors.bottomMargin: 16
                glyph: "compose"; hint: qsTr("Write a note")
                selected: true
                width: 52; height: 52
                onClicked: account.compose()
            }
        }
    }

    Timer { id: copied; interval: 1200 }
    Label {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 10
        text: qsTr("Copied")
        color: win.blue
        padding: 10
        visible: copied.running
        background: Rectangle { radius: 12; color: win.panel }
    }

    component Sheet: Popup {
        anchors.centerIn: Overlay.overlay
        width: Math.min(win.width - 40, 480)
        padding: 22
        modal: true
        focus: true
        background: Rectangle { color: win.panel; radius: 20 }
    }
    Sheet {
        id: search
        onOpened: field.forceActiveFocus()
        onClosed: field.clear()
        TextField {
            id: field
            objectName: "query"
            width: parent.width
            placeholderText: qsTr("Cached notes, #tag, npub or note")
            onAccepted: {
                const query = text
                search.close()
                win.go("search", query)
            }
        }
    }
    Sheet {
        id: help
        objectName: "help"
        height: Math.min(win.height - 36, keys.implicitHeight + 44)
        Flickable {
            anchors.fill: parent
            clip: true
            contentHeight: keys.height
            ScrollBar.vertical: ScrollBar {}
            Column {
                id: keys
                width: parent.width
                spacing: 10
                Label { text: qsTr("Keyboard shortcuts"); font.bold: true; bottomPadding: 8 }
                Repeater {
                    model: [
                        ["J ↓  /  K ↑", qsTr("Next / previous note")],
                        ["Space / ⇧ Space", qsTr("Page down / up")],
                        ["G / ⇧ G", qsTr("First / last note")],
                        ["L → Enter", qsTr("Open thread")],
                        ["H ← Esc ⌫", qsTr("Back")],
                        ["O", qsTr("Open first quote")],
                        ["P / M", qsTr("Author / photo")],
                        ["1  2  3  4", qsTr("Home, photos, mentions, saved")],
                        ["/  Ctrl+F", qsTr("Search")],
                        ["B", qsTr("Toggle local bookmark")],
                        ["Y / ⇧ Y", qsTr("Copy note / author link")],
                        ["Ctrl+R", qsTr("Refresh")],
                        ["N / R", qsTr("New note / reply")],
                        ["Ctrl+Enter", qsTr("Send draft")],
                        ["V / Z", qsTr("React / zap")],
                        ["A", qsTr("Account")],
                        ["? / Q", qsTr("Shortcuts / quit")]
                    ]
                    delegate: RowLayout {
                        required property var modelData
                        width: keys.width
                        Label { Layout.preferredWidth: 138; text: modelData[0]; color: win.blue; font.bold: true }
                        Label { Layout.fillWidth: true; text: modelData[1]; wrapMode: Text.Wrap }
                    }
                }
            }
        }
    }
    Popup {
        id: gallery
        parent: Overlay.overlay
        width: win.width
        height: win.height
        modal: true
        focus: true
        background: Rectangle { color: win.color }
        Image {
            anchors.fill: parent
            source: gallery.visible ? backend.imageSource(win.picture) : ""
            asynchronous: true
            sourceSize: Qt.size(2048,2048)
            fillMode: Image.PreserveAspectFit
            TapHandler { onTapped: gallery.close() }
        }
        IconButton { anchors.right: parent.right; glyph: "close"; hint: qsTr("Close"); onClicked: gallery.close() }
    }
}
