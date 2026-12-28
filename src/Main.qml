import QtQuick
import QtQuick.Controls
import QtQuick.Controls.impl as ControlsImpl
import QtQuick.Controls.Material
import QtQuick.Layouts
import QtCore
import "Commands.js" as Commands
import "NoticeContext.js" as NoticeContext

ApplicationWindow {
    id: win
    width: 900
    height: 840
    minimumWidth: 420
    minimumHeight: 420
    visibility: Window.Windowed
    title: "Feather"
    color: theme.light ? "#ffffff" : "#10171c"
    readonly property color ink: theme.light ? "#293945" : "#e5edf2"
    readonly property color blue: theme.light ? "#2479a9" : "#79c4f2"
    readonly property color muted: theme.light ? "#647582" : "#a8bac6"
    readonly property color wash: theme.light ? "#f0f9ff" : "#172d3a"
    readonly property color panel: theme.light ? "#f5fafd" : "#18232b"
    readonly property real unit: Math.max(14, font.pixelSize)
    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: blue
    Material.foreground: ink
    Material.background: color

    readonly property bool rtl: Qt.locale().textDirection === Qt.RightToLeft
    Settings {
        id: preferences
        location: StandardPaths.writableLocation(StandardPaths.AppConfigLocation) + "/preferences.ini"
        property bool carousel: false
        property bool linkPreviews: true
        property bool welcomed: false
        property bool feedHintSeen: false
    }
    onClosing: issueForm.flush()
    Connections {
        target: Qt.application
        function onAboutToQuit() { issueForm.flush() }
    }
    // Slots belong to feeds for the whole session. Their screen positions
    // can change as new kinds arrive without moving a thread to another feed.
    property var columnFeeds: ["home"]
    property var discoveredFeeds: []
    property int columnIndex: 0
    property int firstColumn: 0
    property var details: []
    readonly property var order: {
        const deck = []
        if (paneAt(0)) {
            for (const feed of paneAt(0).tabs.mainTabs(discoveredFeeds)) {
                deck.push(feed)
                if (details.includes(feed)) deck.push("detail/" + feed)
            }
        }
        return deck
    }
    readonly property int columnWidth: 370
    property bool columnExpanded: false
    property int priorSlot: -1
    function toggleColumnExpansion() {
        if (!columnExpanded)
            priorSlot = order.indexOf(columnFeeds[columnIndex]) - firstColumn
        columnExpanded = !columnExpanded
        layoutColumns()
        if (!columnExpanded) priorSlot = -1
    }
    readonly property int columnCount: backend.loggedIn && !columnExpanded ? Math.max(1, Math.min(order.length, Math.floor(width / columnWidth))) : 1
    readonly property int lastStart: Math.max(0, order.length - columnCount)
    readonly property var pane: paneAt(columnIndex)
    function paneAt(index) {
        const loader = index ? neighbors.itemAt(index - 1) : primary
        return (loader as Loader)?.item
    }
    // Keep the deck and scrollbar geometry fixed through a horizontal
    // gesture. Explicit navigation can still open an undiscovered feed.
    property var pendingFeeds: []
    readonly property bool movingDeck: deckBar.pressed || snap.running || settle.running
        || slide !== 0 || !!pane?.draggingDeck
    onMovingDeckChanged: if (!movingDeck && pendingFeeds.length) Qt.callLater(applyDiscovery)
    function queueDiscovery(names) {
        if (!backend.loggedIn || !names?.length) return
        const fresh = names.filter(name => !discoveredFeeds.includes(name) && !pendingFeeds.includes(name))
        if (!fresh.length) return
        pendingFeeds = pendingFeeds.concat(fresh)
        if (!movingDeck) Qt.callLater(applyDiscovery)
    }
    function applyDiscovery() {
        if (movingDeck || !pendingFeeds.length) return
        const names = pendingFeeds
        pendingFeeds = []
        discover(names)
    }
    function discover(names) {
        if (!backend.loggedIn || !names?.length) return
        const fresh = names.filter(name => !discoveredFeeds.includes(name))
        if (!fresh.length) return
        // New categories can appear between two visible columns. Keep the
        // feed being read in its screen slot, even if its index changes.
        const selected = columnFeeds[columnIndex]
        const slot = order.indexOf(selected) - firstColumn
        discoveredFeeds = discoveredFeeds.concat(fresh)
        firstColumn = Math.max(0, Math.min(lastStart, order.indexOf(selected) - slot))
        Qt.callLater(layoutColumns)
    }
    function ensureColumn(name) {
        const existing = columnFeeds.indexOf(name)
        if (existing >= 0) return existing
        const index = columnFeeds.length
        columnFeeds = columnFeeds.concat(name)
        if (!name.startsWith("detail/"))
            backend.visit(name === "search" ? "lookup" : name, name === "notifications" ? sync.filterArg : "", 0, index)
        return index
    }
    function layoutColumns() {
        if (!backend.loggedIn || !order.length) return
        const at = order.indexOf(columnFeeds[columnIndex])
        firstColumn = Math.max(0, Math.min(lastStart, at, Math.max(firstColumn, at + 1 - columnCount)))
        const columns = order.slice(Math.floor(deckPosition), Math.ceil(deckPosition) + columnCount).map(ensureColumn)
        backend.setColumns(columns, columnIndex)
    }
    property int previousCount: 1
    onColumnCountChanged: {
        if (columnCount > previousCount) {
            const slot = priorSlot >= 0 ? Math.min(priorSlot, columnCount - 1) : Math.floor(columnCount / 2)
            firstColumn = Math.max(0, order.indexOf(columnFeeds[columnIndex]) - slot)
        }
        previousCount = columnCount
        settle.stop()
        snap.stop()
        slide = 0
        Qt.callLater(layoutColumns)
    }
    function activateColumn(index) {
        if (!backend.loggedIn) return
        const changed = index !== columnIndex
        if (changed) {
            if (alerts.editing) alerts.finishSearch()
            actionsFor = ""
            expandedId = ""
            columnIndex = index
        }
        layoutColumns()
        if (!changed) return
        list.reportFocus()
        if (lookup) searchPage.focusQuery()
        else list.forceActiveFocus()
    }
    function showFeed(name) {
        if (!backend.loggedIn || !selector.all.some(item => item[0] === name)) return
        discover([name])
        activateColumn(ensureColumn(name))
    }
    function stepColumn(direction, wrap = false) {
        const next = order.indexOf(columnFeeds[columnIndex]) + direction
        if (!wrap && (next < 0 || next >= order.length)) return
        activateColumn(ensureColumn(order[(next + order.length) % order.length]))
    }
    // Keep partly exposed neighbors live during a drag. Once the gesture
    // settles, only the columns in the window need relay subscriptions.
    property real slide: 0
    readonly property real deckPosition: firstColumn + slide
    Timer {
        id: snap
        interval: 140
        onTriggered: {
            if (win.animate) settle.start()
            else { win.slide = 0; win.layoutColumns() }
        }
    }
    NumberAnimation {
        id: settle
        target: win
        property: "slide"
        to: 0
        duration: 135
        easing.type: Easing.OutCubic
        onFinished: win.layoutColumns()
    }
    function scrollDeck(start) {
        if (columnCount < 2 || !readerAvailable) return
        settle.stop()
        const position = Math.max(0, Math.min(lastStart, start))
        firstColumn = Math.round(position)
        slide = position - firstColumn
        const at = order.indexOf(columnFeeds[columnIndex])
        const next = Math.max(firstColumn, Math.min(firstColumn + columnCount - 1, at))
        activateColumn(ensureColumn(order[next]))
        if (!deckBar.pressed) snap.restart()
    }
    ReaderCommand { sequence: "Alt+F"; onActivated: win.toggleColumnExpansion() }
    ReaderCommand { sequence: "Ctrl+Left"; onActivated: win.stepColumn(win.rtl ? 1 : -1) }
    ReaderCommand { sequence: "Ctrl+Right"; onActivated: win.stepColumn(win.rtl ? -1 : 1) }
    readonly property var list: pane.feed
    readonly property var bar: pane.toolbar
    readonly property var categories: pane.footer
    readonly property var feedHint: pane.hintBubble
    readonly property var selector: pane.tabs
    readonly property var moreReference: pane.moreButton
    readonly property var shareDrag: pane.dragSource
    readonly property var composeFab: pane.composeButton
    readonly property var alerts: pane.filters
    readonly property var searchPage: pane.discovery
    readonly property bool tracker: pane.tracker
    readonly property string repository: pane.repository
    readonly property string issueFilter: pane.issueFilter
    readonly property int issueCount: pane.issueCount
    function openTracker(address) {
        if (address && address !== repository) go("repository", "all/100/" + address)
    }
    function browseIssues(filter, count) {
        if (!tracker || count > 600 || (filter === issueFilter && count === issueCount)) return
        win.pane.restore = filter === issueFilter ? win.pane.position() : {top: true}
        backend.visit("repository", filter + "/" + count + "/" + repository)
    }
    function newIssue(feature) {
        if (!tracker) { issueForm.show(feature); return }
        const hints = backend.profile.issueRepository === repository ? backend.profile.issueRelays || [] : []
        issueForm.show(feature, repository, "", hints)
    }
    property Poll pollOverlay: null
    readonly property bool profilePage: pane.profilePage
    readonly property string hashtag: pane.hashtag
    readonly property bool tagFollowed: pane.tagFollowed
    readonly property bool returning: !!account.bridge?.hasSession
    readonly property bool introducing: !preferences.welcomed && !returning
        && !shares.waiting.length && !shares.pendingLink
    readonly property bool lookup: pane.lookup
    readonly property bool quiet: !introducing && unobstructed && !playback.compactActive
    readonly property bool unobstructed: !lookup && clearReader
    readonly property bool clearReader: readerAvailable && !(alerts.visible && alerts.editing)
    readonly property bool readerAvailable: !startup.active && !playback.choosingSpeed && !firstFollow.visible && !sources.visible && !engagement.visible && !settingsSheet.visible && !lists.visible && !postMenu.visible && !referenceMenu.visible && !appPicker.visible && !quotePicker.visible && !passageMenu.visible && !translation.visible && !verification.visible && !pollOverlay && !playback.fullscreen && !account.active && !issueForm.visible && !readerStatus.visible && !search.visible && !help.visible && !gallery.visible
    readonly property bool reading: quiet && backend.loggedIn
    readonly property var focusedCell: list.currentItem
    readonly property var tile: focusedCell?.note.grid?.[Math.min(win.pane.gridColumn, focusedCell.note.grid.length - 1)]
    readonly property var current: tile?.note || focusedCell?.note || ({})
    function stepPhoto(direction) {
        const span = win.pane.view.gridColumns
        const index = list.currentIndex * span + Math.min(win.pane.gridColumn, focusedCell.note.grid.length - 1) + direction
        if (index < 0 || !backend.get(Math.floor(index / span)).grid?.[index % span]) return
        win.pane.gridColumn = index % span
        jump(Math.floor(index / span))
    }
    function openGrid() {
        if (tile) gallery.showGrid(tile.key)
    }
    readonly property bool picked: reading && !!current.id && !current.gap && !current.tag
    readonly property color rail: theme.light ? "#b9cdd8" : "#425864"
    readonly property bool animate: Application.styleHints.accessibility?.motionPreference !== Qt.ReducedMotion
    property string expandedId: ""
    property string detailPage: backend.mode + "/" + backend.target
    onDetailPageChanged: expandedId = ""
    readonly property string inspectedId: engagement.visible ? engagement.noteId
        : gallery.visible ? gallery.note.id || "" : expandedId
    onInspectedIdChanged: {
        if (gallery.visible) galleryFocus.restart()
        else {
            galleryFocus.stop()
            backend.inspectNote(inspectedId)
        }
    }
    // Skip intermediate notes when an arrow key is held down.
    Timer { id: galleryFocus; interval: 150; onTriggered: backend.inspectNote(win.inspectedId) }
    function toggleDetails(note) { expandedId = expandedId === note.id ? "" : note.id }

    readonly property var openCollection: focusedCell?.focusNote ? focusedCell?.directory : null
    function bookmarkId(row) {
        if (row.zap) return socialNote(row)?.id || row.zap.id || ""
        return [6, 7, 16].includes(row.kind) ? row.parent : row.id
    }
    function socialNote(row) {
        if (!row.zap) return row
        const post = row.quotes?.[0]
        return post?.zapTarget && post.original?.id === post.id ? post : null
    }
    function canAct(row) {
        return !!row && !row.gap && !row.collection && !row.zap && ![6, 7, 16, 17, 30030].includes(row.kind)
    }
    function openTopic(tag, author = "") {
        go("home", "#" + tag + (author ? " " + author : ""))
    }
    function openBookmark(entry) {
        const pointer = backend.bookmarkLink(entry.key, entry.hint || "")
        if (!pointer) {
            if (entry.id) go("thread", entry.id)
            else notify(qsTr("Unsupported address"), true)
            return
        }
        const ref = backend.incomingLink("nostr:" + pointer)
        if (ref.blocked || ref.key === undefined) return
        if (entry.browser || ref.external) openExternalPointer(pointer)
        else go("search", pointer)
    }
    function openQuote(quote) {
        if (!quote) return
        // Keep the original NIP-19 relay hints when a quoted card is opened.
        if (quote.token && backend.isAddress(quote.token)) go("search", quote.token)
        else openReference(quote.key || quote.id)
    }
    function openExternalPointer(pointer) {
        if (!Qt.openUrlExternally("https://njump.to/" + pointer))
            win.notify(qsTr("No browser could open this Nostr link."), true)
    }
    function openTextLink(link) {
        if (/^https:\/\//i.test(link) && backend.isAddress(link)) win.go("search", link)
        else if (/^https?:\/\//i.test(link)) Qt.openUrlExternally(link)
        else if (link.startsWith("nostr:")) {
            const pointer = backend.incomingLink(link)
            if (pointer.blocked) return
            if (pointer.external) win.openExternalPointer(pointer.external)
            else if (pointer.key !== undefined) win.go("search", link)
        } else if (link.startsWith("#")) win.go("search", link)
    }
    function openReference(key) {
        if (!key) return
        if (!key.includes(":")) { go("thread", key); return }
        const pointer = backend.addressLink(key)
        if (pointer) go("search", pointer)
        else {
            const external = backend.addressLink(key, true)
            if (external) Qt.openUrlExternally("https://njump.me/" + external)
            else notify(qsTr("Unsupported address"), true)
        }
    }
    function openNote(row) {
        if (tile && tile.note.id === row.id) win.pane.rememberPhoto(row.id, tile.url)
        if (row.tag) { openTopic(row.tag, row.tagAuthor); return }
        if (row.gap) return
        if (row.project?.url) { Qt.openUrlExternally(row.project.url); return }
        if (row.notificationTarget) {
            const target = row.notificationTarget
            if (target.external) openExternalPointer(target.external)
            else openQuote(target)
            return
        }
        if (row.quotes?.[0]?.unresolved && (row.zap || row.kind === 7)) {
            openQuote(row.quotes[0])
            return
        }
        if (row.zap) {
            if (row.zap.id) go("thread", row.zap.id)
            else if (row.zap.address) openReference(row.zap.address)
            else if (row.notification) {
                // A profile zap has no thread. An anonymous sender must stay
                // anonymous, even if the relay supplied a receipt signer.
                if (row.zap.sender) go("profile", row.zap.sender)
            } else go("profile", row.zap.recipient)
        } else if (row.attestation && backend.mode !== "thread" && backend.mode !== "saved"
                && backend.addressLink(row.address)) openReference(row.address)
        else if (row.id) go("thread", [6, 7, 16].includes(row.kind) ? row.parent : row.id)
    }
    function returnToPosts() {
        if (feedHint.visible) preferences.feedHintSeen = true
        // A feed slot can be showing a nested thread, profile or hashtag.
        // Home returns to the underlying timeline, at its last reading position.
        showFeed("home")
        actionsFor = ""
        if (backend.mode !== "home" || backend.target) {
            let previous = win.pane.places["home/"] || {top: true}
            let keep = 0
            for (let i = win.pane.history.length - 1; i >= 0; --i) {
                const entry = win.pane.history[i]
                if (entry.page === "home" && !entry.arg) {
                    previous = entry
                    keep = i
                    break
                }
            }
            win.pane.history = win.pane.history.slice(0, keep)
            win.pane.restore = Object.assign({}, previous, {toolbar: 1})
            backend.visit("home", "", previous.depth || 0, -1, previous.pageStart || "")
        }
        if (win.pane.restore) win.pane.restore.toolbar = 1
        bar.fraction = 1
    }
    function selectFeed(name, anchor = null) {
        if (bar.floating) preferences.feedHintSeen = true
        actionsFor = ""
        if (name === "search" && !bar.floating) { search.show(true); return }
        if (name === "search" && lookup) { searchPage.switchMode(true); return }
        if (!profilePage && !hashtag && columnFeeds[columnIndex] !== name) {
            showFeed(name)
            return
        }
        const key = name === "notifications" ? sync.filterArg : name === "saved" ? ""
            : profilePage || hashtag ? backend.target : ""
        const pageId = name === "search" ? "lookup" : profilePage && name === "home" ? "profile" : name
        if (pageId === backend.mode && key === backend.target) {
            if (pageId === "home" && !key && list.atYBeginning) refreshFeed()
            else jump(0)
            return
        }
        const here = win.pane.restore ? Object.assign({}, win.pane.restore, {page: backend.mode, arg: backend.target}) : win.pane.position()
        const previous = here.page + "/" + here.arg
        const saved = Object.assign({}, win.pane.places)
        delete saved[previous]
        saved[previous] = here
        const keys = Object.keys(saved)
        if (keys.length > 64) delete saved[keys[0]]
        win.pane.places = saved
        // The home pages share one floating toolbar, even when their list
        // anchors differ. Horizontal navigation only lifts the selector.
        win.pane.restore = Object.assign({}, anchor || win.pane.places[pageId + "/" + key] || {top: true})
        if (bar.floating && (!key || pageId === "notifications")) {
            win.pane.restore.toolbar = pageId === "lookup" ? 1 : here.toolbar ?? bar.fraction
            categories.reveal()
        } else if (key === backend.target && profilePage) {
            // A new tab starts under the profile tabs if the bio has
            // scrolled away. Keep a deeper reading position on a return.
            if (!here.top && win.pane.restore.top)
                win.pane.restore = {top: false, depth: win.pane.restore.depth}
            // Account for the toolbar we are about to reveal. Otherwise it
            // covers the first visible note when returning from another tab.
            if (win.pane.restore.first) {
                const shown = win.pane.restore.toolbar ?? 1
                win.pane.restore.offset = Math.max(-list.fullCover,
                    win.pane.restore.offset - (1 - shown) * list.fullCover)
            }
            win.pane.restore.toolbar = 1
        } else if (key === backend.target && hashtag) {
            win.pane.restore.toolbar = here.toolbar ?? bar.fraction
        }
        if (tracker || backend.mode === "thread" || backend.mode === "search" || (backend.mode === "home" && !hashtag)) win.pane.history = win.pane.history.slice(-23).concat([here])
        backend.visit(pageId, key, win.pane.restore.depth || 0, -1, win.pane.restore.pageStart || "")
    }
    function openPhotoAuthor(author) {
        if (!author) return
        if (columnCount > 1 && !win.pane.detailSource)
            openDetail("profile", author)
        else go("profile", author)
    }
    function openDetail(page, arg) {
        const source = columnFeeds[columnIndex]
        const photos = win.pane.photoSelections
        const opening = !details.includes(source)
        const sourceOffset = order.indexOf(source) - firstColumn
        if (opening) details = details.concat(source)
        const slot = ensureColumn("detail/" + source)
        const detail = paneAt(slot)
        if (opening) detail.sourceOffset = sourceOffset
        detail.reset()
        detail.photoSelections = photos
        detail.restore = {id: page === "thread" ? arg : "", top: page === "profile"}
        backend.visit(page, arg, 0, slot)
        activateColumn(slot)
    }
    function closeDetail() {
        const source = win.pane.detailSource
        if (!source) return
        const offset = win.pane.sourceOffset
        activateColumn(columnFeeds.indexOf(source))
        details = details.filter(feed => feed !== source)
        firstColumn = Math.max(0, order.indexOf(source) - Math.min(offset, columnCount - 1))
        layoutColumns()
    }
    function go(page, arg = "") {
        actionsFor = ""
        if (page === "notifications" || page === "saved") { showFeed(page); return }
        if (!backend.loggedIn || (page === "search" && (!arg.trim() || /nsec1/i.test(arg)))) return
        if (page === backend.mode && arg === backend.target) {
            if (page === "thread") focusThread()
            else jump(0)
            return
        }
        if (columnCount > 1 && !win.pane.detailSource && backend.mode !== "thread"
                && ((page === "thread" && /^[a-f0-9]{64}$/.test(arg))
                    || (page === "search" && backend.isThreadLink(arg)))) {
            openDetail(page, arg)
            return
        }
        // Reopening a pointer can supply a new relay for a missing event.
        // Refresh the lookup without adding the same destination to Back.
        if (page !== "search" || !backend.isCurrentReference(arg))
            win.pane.history = win.pane.history.slice(-23).concat([win.pane.position()])
        win.pane.restore = {id: page === "thread" ? arg : "", top: page !== "thread"}
        backend.visit(page, arg)
    }
    function back() {
        if (actionsFor) { actionsFor = ""; return }
        if (!win.pane.history.length) {
            if (win.pane.detailSource) closeDetail()
            else if (columnCount === 1 && columnIndex !== 0) showFeed("home")
            return
        }
        win.pane.restore = win.pane.history[win.pane.history.length - 1]
        win.pane.history = win.pane.history.slice(0, -1)
        const saved = win.pane.restore
        backend.visit(saved.page, saved.page === "notifications" ? sync.filterArg : saved.arg,
                      saved.depth || 0, -1, saved.pageStart || "", saved.expansion || {})
    }
    function focusThread() {
        const index = backend.locate(backend.profile.threadId || "")
        if (index < 0 || win.pane.restore) return
        win.pane.keyboard = true
        list.cancelFlick()
        bar.fraction = 1
        list.pinHeader = false
        list.currentIndex = index
        list.setEntry(index, 0)
        list.alignRow(index, -list.cover)
    }
    function jump(i) {
        actionsFor = ""
        if (feedHint.visible) preferences.feedHintSeen = true
        if (i <= 0) bar.fraction = 1
        if (!list.count) {
            if (i <= 0 && profilePage) {
                list.pinHeader = true
                list.showBeginning()
                if (win.pane.restore) win.pane.restore = {top: true, toolbar: 1}
            }
            return
        }
        const before = list.contentY
        list.pinHeader = i <= 0
        win.pane.keyboard = true
        list.currentIndex = Math.max(0, Math.min(i, list.count-1))
        list.positionViewAtIndex(list.currentIndex, ListView.Contain)
        if (i <= 0) list.showBeginning()
        else {
            // Moving up brings the full header back. Leave room for it above
            // the selected row even if it was previously offscreen.
            if (list.currentItem && list.currentItem.y < Math.max(before, list.contentY) + list.cover)
                list.contentY = Math.max(list.startY, list.currentItem.y - list.fullCover)
            // Keep the entire selection frame above the floating controls
            // whenever the selected row fits in the remaining viewport.
            if (bar.floating && list.currentItem) {
                const end = list.currentItem.y + list.currentItem.height
                const needed = end - list.height + list.bottomMargin
                const start = list.currentItem.y - list.cover
                list.contentY = Math.max(list.contentY, Math.min(needed, start))
            }
            list.followScroll(list.contentY - before)
        }
        if (!gallery.visible && i >= list.count-6) backend.more()
    }
    function stepNote(direction) {
        const row = win.focusedCell
        const next = list.currentIndex + direction
        if (row?.focusNote && row.note.kind === 30023) {
            // A whole article is one list item. Read through it before
            // moving to the replies, even when it is the only item.
            const top = row.y - list.fullCover
            const bottom = row.y + row.height - list.height
            const y = list.contentY
            if (direction > 0 ? y < bottom - 1 : y > top + 1) {
                const step = direction * Math.round(win.unit * 4)
                scrollTo(direction > 0 ? Math.min(y + step, bottom) : Math.max(y + step, top))
                return
            }
            if (next < 0 || next >= list.count) return
        }
        // Coming back from the first reply should land on the last paragraph.
        if (direction < 0 && next >= 0 && win.detailNote.kind === 30023
                && backend.get(next).id === backend.profile.threadId) {
            actionsFor = ""
            win.pane.keyboard = true
            list.pinHeader = false
            list.currentIndex = next
            list.positionViewAtIndex(next, ListView.End)
            return
        }
        jump(next)
    }
    function scroll(direction) {
        scrollTo(list.contentY + direction * (list.height - list.cover) * 0.85)
        if (direction > 0) list.loadMoreIfNeeded()
    }
    function scrollTo(y) {
        actionsFor = ""
        if (feedHint.visible) preferences.feedHintSeen = true
        list.cancelFlick()
        list.pinHeader = false
        const before = list.contentY
        list.contentY = Math.max(list.startY, Math.min(list.originY + list.contentHeight + list.bottomMargin - list.height, y))
        list.followScroll(list.contentY - before)
        list.forceLayout()
        const i = list.indexAt(10, list.contentY + list.cover + 20)
        if (i >= 0) list.currentIndex = i
    }
    function showCatalog(row, pictures, at = 0) {
        if (!pictures?.length) return
        if (row.catalog?.app && canAct(row)) gallery.show(row, at, pictures)
        else showAlbum({photos: pictures}, at)
    }
    function showAlbum(row, at = 0) {
        if (row && row.photos?.length) gallery.show(canAct(row) ? row
            : {photos: row.photos, mediaInfo: row.mediaInfo, receiptId: row.zap ? row.id : ""}, at)
    }
    function quoteAlbum(entry, owner, url) {
        const at = entry.galleryPhotos?.indexOf(url) ?? -1
        if (at < 0 || !entry.id || entry.original?.id !== entry.id || !canAct(entry)) {
            showAlbum({photos: [url], mediaInfo: entry.mediaInfo || ({})})
            return
        }
        gallery.show(Object.assign({}, entry, {quoteOwner: owner}), at, entry.galleryPhotos)
    }
    function refreshQuoteAlbum() {
        const owner = gallery.note.quoteOwner
        const row = owner === "bio:" + backend.target ? {quotes: backend.profile.bioQuotes} : backend.findNote(owner)
        const card = [row?.reference, ...(row?.quotes || [])].find(item => item?.id === gallery.note.id
            && item.original?.id === item.id && item.galleryPhotos?.includes(gallery.current))
        if (card && canAct(card)) gallery.note = Object.assign({}, card, {quoteOwner: owner})
        else gallery.close()
    }
    function notify(value, warning = false) {
        notices.push(value, warning)
    }
    function copy(id, profile) {
        backend.copy(id, profile)
        notify(qsTr("Copied"))
    }
    function openParent(row) {
        if (row.parentUrl) Qt.openUrlExternally(row.parentUrl)
        else if (row.parentPointer) go("search", row.parentPointer)
        else if (row.parentKey) openReference(row.parentKey)
    }
    function summary(row) {
        if (row.gap) return ""
        if (row.parentName) return row.parentName + (row.parentExcerpt ? " · " + row.parentExcerpt : "")
        if (!row.parentPending && !row.parentSummary) return ""
        return row.parentSummary?.trim() || qsTr("Reply")
    }

    Connections {
        target: backend
        function onChanged() {
            if (alerts.visible && win.actionsFor && backend.locate(win.actionsFor) < 0) win.actionsFor = ""
            if (gallery.visible && gallery.gridKeys.length) {
                if (backend.mode === "photos") gallery.refreshGrid()
                else gallery.close()
            } else if (gallery.visible && gallery.note.quoteOwner) {
                win.refreshQuoteAlbum()
            } else if (gallery.visible && gallery.note.receiptId) {
                if (!backend.findNote(gallery.note.receiptId)?.zap) gallery.close()
            } else if (gallery.visible && gallery.note.id) {
                const currentNote = backend.findNote(gallery.note.id)
                if (currentNote?.id && win.canAct(currentNote)) gallery.note = currentNote
                else gallery.close()
            }
            if (postMenu.visible) {
                const refreshed = backend.findNote(postMenu.row.id)
                if (!refreshed?.id || refreshed.gap) postMenu.close()
                else postMenu.row = refreshed
            }
        }
        function onRebroadcastResult(id, error) {
            if (error) notices.push(error, true, qsTr("Rebroadcast") + "\n" + id + "\n" + error)
            else win.notify(qsTr("Note rebroadcast"))
        }
        function onReportResult(target, status, id, diagnostic) {
            if (status === "sent") win.notify(qsTr("Report published"))
        }
        function onPhotosSaved(saved, total) {
            win.notify(qsTr("Saved %1 of %2 images to Pictures/Feather").arg(saved).arg(total), saved !== total)
        }
        function onPhotoCopied(ok) { win.notify(ok ? qsTr("Image file copied") : qsTr("Could not copy image file"), !ok) }
        function onPhotoResolved(source, destination) {
            if (!gallery.visible || gallery.covered || gallery.current !== source) return
            if (!destination.toString().startsWith("https://") || !Qt.openUrlExternally(destination))
                win.notify(qsTr("Image unavailable"), true)
        }
        function onPhotoSaved(path) { win.notify(path || qsTr("Image unavailable"), !path) }

    }

    function closeReaderOverlays() {
        appPicker.close()
        playback.close()
        gallery.close()
        search.close()
        sources.close()
        engagement.close()
        settingsSheet.close()
        lists.close()
        passageMenu.close()
        postMenu.close()
        referenceMenu.close()
        quotePicker.close()
        translation.close()
        verification.close()
        help.close()
        pollOverlay?.closeVoters()
        if (alerts.editing) alerts.finishSearch()
    }

    AccountSettings {
        id: sync
        bridge: account.bridge
    }
    onActiveChanged: if (active && sync) sync.refresh()

    IdentityDetails {
        id: verification
        onCopied: win.notify(qsTr("Copied"))
    }
    InvoicePayments {
        id: invoices
        bridge: account.bridge
        owner: account.pubkey
        connected: account.wallet
        available: win.reading && win.active && !account.busy && !account.paying
        onWarning: message => win.notify(message, true)
    }
    Account {
        id: account
        signingIssue: issueForm.stage === "signing"
        identityDetails: verification
        objectName: "account"
        proofOfWork: sync.proofOfWork
        preferredServer: sync.preferredServer
        onPubkeyChanged: {
            gifSearch.forget()
            notices.clear()
            readerStatus.defer()
            playback.videoRatios = ({})
            issuePublisher.session(pubkey)
            win.actionsFor = ""
            win.closeReaderOverlays()
            quickSearch.clearSession()
            win.expandedId = ""
            passageMenu.clear()
            postMenu.row = ({})
            postMenu.passage = ""
            translations.reset()
            identities.reset()
            settle.stop()
            snap.stop()
            win.slide = 0
            if (win.columnExpanded) win.toggleColumnExpansion()
            win.columnIndex = 0
            win.firstColumn = 0
            win.pane.reset()
            win.details = []
            win.columnFeeds = ["home"]
            win.pendingFeeds = []
            win.discoveredFeeds = []
            if (pubkey && !win.introducing) preferences.welcomed = true
            if (pubkey) {
                backend.login(pubkey)
                backend.visit("home")
                win.firstColumn = Math.max(0, win.order.indexOf("home") - Math.floor(win.columnCount / 2))
            } else backend.logout()
            sync.session(pubkey)
            win.layoutColumns()
        }
        onRequestMute: person => { if (!win.isMuted(person.author)) win.editPerson(person, true) }
        onActionNotice: (message, warning, details) => notices.push(message, warning, details)
        onDraftOpened: target => notices.invalidate("draft", target)
        onDraftClosed: draft => notices.push(qsTr("Reopen draft"), false, "", null, draft)
        onPublished: event => backend.published(event)
        onViewSettings: settingsSheet.open()
        onViewRecipient: key => {
            gallery.close()
            win.go("profile", key)
        }
    }
    ShareInbox {
        id: shares
        anchors.fill: parent
        z: 100
        session: account
        readonly property bool handoff: !!pendingLink || waiting.length > 0
        onHandoffChanged: if (handoff && backend.loggedIn) preferences.welcomed = true
        readonly property bool available: !startup.active && !shareDrag.active && !firstFollow.visible
        acceptsDrops: win.readerAvailable && !win.introducing && !shareDrag.active && !playback.compactActive
        // Reader overlays can yield immediately. Let the user finish any
        // account action or issue draft before opening a new composer.
        canCompose: available && !account.active && !issueForm.visible
        onImageRequested: (image, upload) => {
            dismissOverlays()
            account.pasteImage(image, upload)
        }
        onComposeRequested: (files, upload) => {
            dismissOverlays()
            account.attach(files, upload)
        }
        function dismissOverlays() {
            if (crashNotice.details) readerStatus.offered = true
            readerStatus.defer()
            win.closeReaderOverlays()
        }
        linkReady: available && account.linkReady
            && (!issueForm.visible || (!issueForm.secret && !issueForm.tooLong && !issueForm.composing))
        onOpenLink: (raw, pointer) => {
            if (pointer.external) {
                win.openExternalPointer(pointer.external)
                return
            }
            account.closeForLink()
            issueForm.close()
            dismissOverlays()
            // Pass the original pointer so scoped relay hints survive routing.
            win.go("search", raw)
        }
        blue: win.blue
        panel: win.panel
        onNotice: message => win.notify(message, true)
    }
    SourcePicker {
        id: sources
        panel: win.panel
        accent: win.blue
        ink: win.ink
        onTopic: tag => win.openTopic(tag)
        onProfile: key => win.go("profile", key)
    }
    Engagement {
        id: engagement
        onProfile: key => win.go("profile", key)
        onThread: id => win.go("thread", id)
        Connections {
            target: backend
            function onChanged() {
                if (!engagement.visible) return
                const note = backend.findNote(engagement.noteId)
                if (note?.id && !note.gap) engagement.refresh(note)
                else engagement.close()
            }
        }
    }
    IssueComposer {
        id: issueForm
        owner: account.pubkey
        signerBusy: account.busy
        onNotice: (message, warning) => win.notify(message, warning)
    }
    Connections {
        target: issuePublisher
        function onPublished(event, relay) { backend.published(event, relay) }
    }
    Preferences {
        id: settingsSheet
        state: sync
        carousel: preferences.carousel
        linkPreviews: preferences.linkPreviews
        onPreviewsChange: enabled => preferences.linkPreviews = enabled
        onLayoutChange: enabled => preferences.carousel = enabled
        onWallet: account.showWallet()
        onLogout: {
            if (account.busy) return
            if (invoices.paying) { win.notify(qsTr("Wait for the invoice payment to finish.")); return }
            if (account.paying) { win.notify(qsTr("Wait for pending zaps before signing out.")); return }
            listEdits.cancel()
            account.logout()
        }
        onProfile: key => win.go("profile", key)
        onOpenLists: tab => lists.show(tab)
        onUnlock: event => account.unlockList(event)
        onTracker: win.openTracker(featherRepository)
        onComposeIssue: feature => issueForm.show(feature)
        onFeather: win.go("search", "npub1r7u5wcxpv0fknn486uarrlset92caxntmwn22nvw2fjan630m03stxw3t3")
    }

    ListEdits {
        id: listEdits
        noticeStack: notices
        owner: account.pubkey
        bridge: account.bridge
        paused: account.busy || account.active || issueForm.visible
    }
    Lists {
        id: lists
        edits: listEdits
        sensitive: backend.sensitive
        onToggleSensitive: show => sync.edit({showSensitive: show})
        onEdit: (kind, tag, target, add, label) => {
            if (kind === 10000) listEdits.enqueue(kind, tag, target, add, label)
            else account.editList(kind, tag, target, add, label)
        }
        onUnlock: event => account.unlockList(event)
        onProfile: key => win.go("profile", key)
        onHashtag: tag => win.go("search", "#" + tag)
    }

    Playback {
        id: playback
        signerAccount: account
        pickingApp: appPicker.visible
        onOpenFile: asShare => appPicker.show(asShare)
        linkPreviews: preferences.linkPreviews
        onSpeedChanged: message => win.notify(message)
        // Only decoded sizes are shared across posts. An author's imeta
        // dimensions are hints for that post, not other uses of the URL.
        property var videoRatios: ({})
        function rememberRatio(url, ratio) {
            if (!identity || !url || !(ratio >= 1 / 16 && ratio <= 16) || videoRatios[url] === ratio) return
            const next = Object.assign({}, videoRatios)
            delete next[url]
            const keys = Object.keys(next)
            if (keys.length >= 256) delete next[keys[0]]
            next[url] = ratio
            videoRatios = next
        }
        cover: list.cover
        bottomInset: bar.floating ? categories.height : 0
        onOpenSource: id => win.go("thread", id)
        viewport: list
        identity: account.pubkey
        suspended: win.introducing || !backend.loggedIn || postMenu.visible || referenceMenu.visible || (appPicker.visible && !appPicker.media) || quotePicker.visible || passageMenu.visible || translation.visible || verification.visible || (alerts.visible && alerts.editing) || sources.visible || engagement.visible || settingsSheet.visible || lists.visible || account.active || issueForm.visible || readerStatus.visible || gallery.visible || search.visible || help.visible || !!win.pollOverlay
    }

    component Key: CommandKey { enabled: win.reading }
    component NoteKey: CommandKey { enabled: win.picked }
    CommandKey { sequence: "Q"; enabled: win.unobstructed || startup.active; onActivated: Qt.quit() }
    CommandKey { sequence: "Ctrl+,"; enabled: win.quiet; onActivated: settingsSheet.open() }
    CommandKey { sequence: "A"; enabled: win.quiet; onActivated: account.showAccount() }
    Shortcut {
        sequences: ["Return", "Enter", "N", "Ctrl+N"]
        autoRepeat: false
        enabled: win.quiet && !backend.loggedIn
        onActivated: account.showAccount()
    }
    Shortcut { sequences: ["?", "Ctrl+K"]; autoRepeat: false; enabled: !startup.active && !win.introducing && !(alerts.visible && alerts.editing) && !sources.visible && !engagement.visible && !settingsSheet.visible && !lists.visible && !postMenu.visible && !referenceMenu.visible && !appPicker.visible && !quotePicker.visible && !passageMenu.visible && !translation.visible && !verification.visible && !win.pollOverlay && !playback.fullscreen && !account.active && !issueForm.visible && !readerStatus.visible && !firstFollow.visible && !search.visible && !gallery.visible; onActivated: help.visible ? help.close() : help.showCommands() }
    CommandKey { sequence: "Shift+T"; enabled: (win.reading && !alerts.visible) || engagement.visible; onActivated: blockTime.cycle() }
    Key { sequence: "W"; onActivated: account.showWallet() }
    Key { command: win.tile ? "gridDown" : "J"; sequence: "J"; onActivated: stepNote(1) }
    Key { command: win.tile ? "gridUp" : "K"; sequence: "K"; onActivated: stepNote(-1) }
    Key { sequence: "Down"; onActivated: openCollection ? openCollection.stepEntry(1) : stepNote(1) }
    Key { sequence: "Up"; onActivated: openCollection ? openCollection.stepEntry(-1) : stepNote(-1) }
    Key { sequence: "G"; onActivated: jump(0) }
    Key { sequence: "Shift+G"; onActivated: jump(list.count-1) }
    Key {
        sequence: "Space"
        autoRepeat: false
        onActivated: {
            if (win.picked) {
                const video = playback.closestSelected(true)
                if (video) { video.toggle(); return }
                win.openSelectedPhoto()
                if (gallery.visible) return
            }
            win.scroll(1)
        }
    }
    Key { sequence: "Shift+Space"; onActivated: scroll(-1) }
    Key { sequence: "PgDown"; onActivated: scroll(1) }
    Key { sequence: "PgUp"; onActivated: scroll(-1) }
    Key {
        sequence: "Escape"
        onActivated: {
            const post = win.focusedCell?.post
            if (post?.selection) post.selectedEditor.deselect()
            else if (win.columnExpanded) win.toggleColumnExpansion()
            else win.back()
        }
    }
    Key { command: win.tile ? "gridLeft" : "H"; sequences: ["H", "Left"]; onActivated: tile ? stepPhoto(-1) : back() }
    Key { sequence: "Backspace"; onActivated: back() }
    Key { sequence: "/"; onActivated: win.selectFeed("search") }
    Key {
        sequence: "Ctrl+F"
        command: "searchAlerts"
        applicable: alerts.visible
        onActivated: {
            if (!alerts.visible) { win.selectFeed("search"); return }
            list.pinHeader = true
            bar.fraction = 1
            if (list.count) list.currentIndex = 0
            list.showBeginning()
            alerts.focusSearch()
        }
    }
    Key { sequence: "Ctrl+Shift+F"; onActivated: search.show(false) }
    readonly property bool browsingTabs: win.clearReader && !win.introducing && backend.loggedIn && categories.visible
    CommandKey { sequence: "Escape"; enabled: win.lookup && win.browsingTabs; onActivated: win.columnExpanded ? win.toggleColumnExpansion() : win.pane.history.length ? win.back() : win.returnToPosts() }
    CommandKey { sequence: "Ctrl+F"; command: "/"; enabled: win.lookup && win.browsingTabs; onActivated: searchPage.switchMode(true) }
    CommandKey { sequence: "Ctrl+Shift+F"; enabled: win.lookup && win.browsingTabs; onActivated: searchPage.switchMode(false) }
    // Modified shortcuts remain usable while a feed's search field has focus.
    // Keep ordinary typing and horizontal scrolling inside the field.
    component ReaderCommand: CommandKey {
        enabled: win.readerAvailable && backend.loggedIn && !win.introducing && !playback.compactActive
        autoRepeat: false
    }
    component CycleTab: ReaderCommand {
        required property int direction
        onActivated: {
            if (win.columnCount > 1 && !win.profilePage && !win.hashtag) { win.stepColumn(direction, true); return }
            if (!categories.visible) return
            if (alerts.editing) alerts.finishSearch()
            selector.cycle(direction)
        }
    }
    CycleTab { sequence: "Ctrl+Tab"; direction: 1 }
    CycleTab { sequence: "Ctrl+Shift+Tab"; direction: -1 }
    CommandKey {
        sequences: ["Return", "Enter", "L", "Right"]
        enabled: win.reading && !!win.current.tag
        onActivated: win.openNote(win.current)
    }
    CommandKey {
        sequence: "Shift+P"
        enabled: win.reading && !!win.current.reposters?.length
        onActivated: sources.show(win.current.reposters, false)
    }
    CommandKey {
        sequence: "Shift+H"
        enabled: win.reading && !!win.current.matchedTags?.length
        onActivated: sources.show(win.current.matchedTags, true)
    }
    Key { sequence: "Ctrl+L"; onActivated: lists.show("following") }
    Key { sequence: "Shift+F"; autoRepeat: false; onActivated: win.followHere() }
    Key {
        sequence: "Shift+A"
        autoRepeat: false
        onActivated: {
            if (win.actionsFor) win.actionsFor = ""
            else win.togglePerson(win.actionToken, win.actionPerson)
        }
    }
    Key { sequence: "Shift+R"; onActivated: win.reportPerson(win.revealedPerson || win.actionPerson) }
    Key { sequence: "Shift+M"; autoRepeat: false; onActivated: win.muteHere() }
    Key { sequence: "0"; onActivated: selectFeed("hashtags") }
    Key { sequence: "Ctrl+0"; onActivated: selectFeed("projects") }
    Key { sequence: "Ctrl+7"; onActivated: selectFeed("zaps") }
    Key { sequence: "Ctrl+8"; onActivated: selectFeed("attestations") }
    Key { sequence: "Ctrl+9"; onActivated: selectFeed("recipes") }
    component FilterKey: CommandKey { command: "notifications:" + sequence; enabled: win.reading && alerts.visible }
    FilterKey { sequence: "Alt+1"; onActivated: alerts.toggle(1) }
    FilterKey { sequence: "Alt+2"; onActivated: alerts.toggle(2) }
    FilterKey { sequence: "Alt+3"; onActivated: alerts.toggle(4) }
    FilterKey { sequence: "Alt+4"; onActivated: alerts.toggle(8) }
    FilterKey { sequence: "Alt+5"; onActivated: alerts.toggle(16) }
    FilterKey { sequence: "Alt+0"; onActivated: alerts.change(0) }
    Key { sequence: "Ctrl+1"; onActivated: selectFeed("reactions") }
    Key { sequence: "Ctrl+2"; onActivated: selectFeed("podcasts") }
    Key { sequence: "Ctrl+3"; onActivated: selectFeed("bookmarks") }
    Key { sequence: "Ctrl+4"; onActivated: selectFeed("people") }
    Key { sequence: "Ctrl+5"; onActivated: selectFeed("apps") }
    Key { sequence: "Ctrl+6"; onActivated: selectFeed("emoji") }
    CommandKey { sequence: "Home"; enabled: win.reading && bar.floating; onActivated: win.returnToPosts() }
    CommandKey { sequence: "Shift+Home"; enabled: win.reading && backend.mode === "thread"; onActivated: win.focusThread() }
    Key { sequence: "1"; onActivated: selectFeed("home") }
    Key { sequence: "2"; onActivated: selectFeed("photos") }
    Key { sequence: "3"; onActivated: bar.floating ? selectFeed("notifications") : go("notifications") }
    Key { sequence: "4"; onActivated: go("saved") }
    Key { sequence: "["; onActivated: win.columnCount > 1 && !profilePage && !hashtag ? win.stepColumn(-1) : selector.move(-1) }
    Key { sequence: "]"; onActivated: win.columnCount > 1 && !profilePage && !hashtag ? win.stepColumn(1) : selector.move(1) }
    Key { sequence: "5"; onActivated: selectFeed("videos") }
    Key { sequence: "6"; onActivated: selectFeed("articles") }
    Key { sequence: "7"; onActivated: selectFeed("highlights") }
    Key { sequence: "8"; onActivated: selectFeed("polls") }
    Key { sequence: "9"; onActivated: selectFeed("voice") }
    Key { sequence: "C"; onActivated: {
        preferences.carousel = !preferences.carousel
        notify(preferences.carousel ? qsTr("Carousel") : qsTr("Stacked photos"))
    } }
    function refreshFeed() {
        if (!backend.loggedIn || win.lookup || list.refreshing) return
        if (alerts.visible && sync.warning) sync.refresh(true)
        if (backend.mode !== "thread") win.pane.restore = {top: true}
        list.requesting = true
        backend.visit(backend.mode, backend.target)
    }
    Key { sequence: "Alt+D"; autoRepeat: false; onActivated: readerStatus.show(win.pane.details) }
    Key { sequence: "Ctrl+R"; autoRepeat: false; onActivated: win.refreshFeed() }
    Key { sequence: "Ctrl+I"; onActivated: win.openTracker(featherRepository) }
    Key { sequence: "Ctrl+Shift+I"; onActivated: win.newIssue(false) }
    Key { sequence: "I"; applicable: !!current.issue?.repository || current.kind === 30617; onActivated: win.openTracker(current.issue?.repository || (current.kind === 30617 ? current.address : "")) }
    component TrackerKey: CommandKey { command: "tracker:" + sequence; enabled: win.reading && win.tracker }
    TrackerKey { sequence: "Alt+0"; onActivated: win.browseIssues("all", win.issueCount) }
    TrackerKey { sequence: "Alt+1"; onActivated: win.browseIssues("open", win.issueCount) }
    TrackerKey { sequence: "Alt+2"; onActivated: win.browseIssues("closed", win.issueCount) }
    TrackerKey { sequence: "Ctrl+Down"; applicable: !!backend.profile.moreIssues; onActivated: if (backend.profile.moreIssues) win.browseIssues(win.issueFilter, win.issueCount + 100) }
    function compose(pick = false) {
        const person = profilePage && backend.target !== account.pubkey
            ? {author: backend.target, name: backend.profile.name || ""} : null
        account.compose(pick, person)
    }
    Key { sequence: "N"; autoRepeat: false; onActivated: win.compose() }
    ReaderCommand { sequence: "Ctrl+N"; onActivated: account.open("compose", {}, "", "compose") }
    Key { sequence: "Ctrl+O"; onActivated: win.compose(true) }
    Key {
        sequence: "Ctrl+V"
        onActivated: if (!incomingMedia.pasteShared()) win.notify(qsTr("Copy a Nostr link, image or local files first."))
    }
    NoteKey { sequence: "X"; applicable: !!win.focusedCell?.post?.canToggleText(); onActivated: win.focusedCell?.post?.toggleText() }
    CommandKey { sequence: "Shift+L"; enabled: win.picked && !!win.tile; autoRepeat: false; onActivated: openNote(current) }
    NoteKey { command: win.tile ? "gridRight" : "L"; sequences: ["L", "Right"]; autoRepeat: !!win.tile; onActivated: tile ? stepPhoto(1) : openCollection ? openCollection.openCurrent() : openNote(current) }
    NoteKey { command: win.tile ? "openGrid" : "Return"; sequence: "Return"; autoRepeat: false; onActivated: tile ? openGrid() : openCollection ? openCollection.openCurrent() : openNote(current) }
    CommandKey {
        sequence: "."
        enabled: win.reading && (!!win.current.moreBranch || ["earlier", "missing"].includes(win.current.gap))
        onActivated: win.focusedCell.expand()
    }
    CommandKey {
        sequences: ["Return", "Enter"]
        command: "deleted"
        applicable: win.current.gap === "deleted"
        enabled: win.reading && !!win.current.gap
        onActivated: win.focusedCell.item.activate()
    }
    Shortcut {
        sequences: ["O", "Right", "L"]
        enabled: win.reading && (win.current.gap === "repost" || !!win.current.listId)
        onActivated: win.focusedCell.item.activate()
    }
    CommandKey {
        sequences: ["Shift+Return", "Shift+Enter"]
        enabled: win.reading && !!win.current.listId
        onActivated: win.go("thread", win.current.listId)
    }
    QuotePicker {
        id: quotePicker
        property bool fromBio: false
        row: fromBio ? {id: "bio:" + backend.target, quotes: backend.profile.bioQuotes || []} : win.current
        panel: win.panel
        wash: win.wash
        ink: win.ink
        muted: win.muted
        onChosen: entry => win.openQuote(entry)
    }
    NoteKey {
        sequence: "Alt+P"
        applicable: !!current.highlight?.author
        onActivated: if (current.highlight?.author) go("profile", current.highlight.author)
    }
    NoteKey { applicable: !!(current.parentUrl || current.parentPointer || current.parentKey); sequence: "Alt+Up"; onActivated: win.openParent(current) }
    NoteKey { sequence: "Shift+O"; applicable: !!current.quotes?.length; onActivated: { quotePicker.fromBio = false; quotePicker.show() } }
    CommandKey {
        sequence: "Ctrl+Shift+O"
        enabled: win.reading && win.profilePage && !!backend.profile.bioQuotes?.length
        onActivated: { quotePicker.fromBio = true; quotePicker.show() }
    }
    NoteKey {
        sequence: "O"
        command: current.highlight ? "highlight" : "O"
        applicable: !!current.highlight || !!current.attestation || !!current.quotes?.length
        onActivated: {
            if (current.highlight?.key) win.openReference(current.highlight.key)
            else if (current.highlight?.url) Qt.openUrlExternally(current.highlight.url)
            else if (current.attestation?.pending) win.openQuote(current.attestation.pending)
            else if (current.attestation?.subject) win.openReference(current.attestation.subject)
            else win.openQuote(current.quotes?.[0])
        }
    }
    CommandKey {
        sequence: "P"
        enabled: win.reading && ["muted", "spam"].includes(win.current.gap) && !!win.focusedCell?.item?.revealed
        onActivated: go("profile", current.mutedAuthor)
    }
    NoteKey {
        sequence: "P"
        onActivated: {
            const actor = current.notification === "zap" ? current.zap?.sender : current.author
            if (tile) openPhotoAuthor(actor)
            else if (actor) go("profile", actor)
        }
    }
    readonly property var actionPost: socialNote(current)
    component ActionKey: CommandKey { autoRepeat: false; enabled: win.picked && win.canAct(win.actionPost) }
    readonly property var replyTarget: focusedCell?.post?.selectionRow || actionPost
    NoteKey {
        sequence: "R"
        enabled: win.picked && win.canAct(win.replyTarget)
        onActivated: account.reply(win.replyTarget, win.focusedCell?.selection || "")
    }
    NoteKey {
        sequence: "Shift+Q"
        enabled: win.picked && win.canAct(win.replyTarget)
        onActivated: account.quote(win.replyTarget)
    }
    ActionKey { sequence: "T"; onActivated: account.quickRepost(actionPost) }
    ActionKey { sequence: "Ctrl+Shift+T"; onActivated: account.repost(actionPost) }
    readonly property bool canHoldDelete: picked && canDelete(current) && !account.busy
    Connections {
        target: deleteKey
        function onPressed() {
            if (!win.canHoldDelete) return
            clearHold.stop()
            keyboardTrash.actionKey = win.current.id
            keyboardTrash.begin(Qt.Key_Delete)
        }
        function onReleased(coast) {
            keyboardTrash.release(Qt.Key_Delete, coast)
            clearHold.restart()
        }
    }
    Timer { id: clearHold; interval: 670; onTriggered: keyboardTrash.actionKey = "" }
    HoldAction {
        id: keyboardTrash
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: bar.floating ? 84 : 24
        z: 20
        actionKey: ""
        activeFocusOnTab: false
        selected: true
        glyph: "trash"
        tint: win.moderation
        label: qsTr("Hold Delete to request deletion")
        visible: !!actionKey && win.canHoldDelete && actionKey === win.current.id
        onVisibleChanged: if (!visible) actionKey = ""
        onConfirmed: if (win.canHoldDelete && actionKey === win.current.id) account.removePost(win.current)
        Rectangle { anchors.fill: parent; radius: 24; color: win.panel; z: -1 }
    }
    readonly property var bioSelection: profilePage ? list.profileHeader?.quoteSelection : null
    CommandKey {
        sequence: "Menu"
        enabled: win.picked || (win.reading && !!win.bioSelection)
        onActivated: {
            if (win.bioSelection) {
                const {row, editor} = win.bioSelection
                passageMenu.show(row, editor, "", false, translation.eligible(row, editor.plainSelection), true)
                return
            }
            const post = win.focusedCell?.post
            if (post?.selection) post.context(win.replyTarget, post.selectedEditor, "", true)
            else postMenu.openFor(win.actionPost || win.current, true)
        }
    }
    CommandKey {
        sequence: "Ctrl+T"
        enabled: win.picked || (win.reading && !!win.bioSelection)
        onActivated: {
            if (win.bioSelection) translation.request(win.bioSelection.row, win.bioSelection.editor.plainSelection)
            else translation.request(win.replyTarget, win.focusedCell?.selection || "")
        }
    }
    readonly property var openDetails: focusedCell?.post?.detailsPanel || null
    component RelayKey: CommandKey { enabled: !!win.openDetails?.canSelectRelay }
    CommandKey {
        sequence: "Alt+A"
        autoRepeat: false
        enabled: !!win.openDetails?.current && !!win.openDetails?.brand
        onActivated: win.openDetails.openClient()
    }
    RelayKey { sequence: "Alt+Left"; onActivated: win.openDetails.stepRelay(-1) }
    RelayKey { sequence: "Alt+Right"; onActivated: win.openDetails.stepRelay(1) }
    RelayKey { sequence: "Alt+Y"; autoRepeat: false; onActivated: win.openDetails.copySelectedRelay() }
    ActionKey { sequence: "D"; onActivated: tile || current.zap ? engagement.show(actionPost, "") : win.toggleDetails(current) }
    ActionKey { sequence: "E"; onActivated: engagement.show(actionPost, "") }
    ActionKey { sequence: "V"; onActivated: account.quickReaction(actionPost) }
    ActionKey { sequence: ";"; onActivated: account.reactionMenu(actionPost) }
    ActionKey { sequences: ["Shift+V", "Ctrl+Shift+V"]; onActivated: account.react(actionPost) }
    ActionKey { sequence: "Z"; onActivated: account.tapZap(actionPost) }
    ActionKey { sequence: "Shift+Z"; onActivated: account.zapMenu(actionPost, win.focusedCell?.post?.zapAnchor) }
    ActionKey { sequence: "Ctrl+Shift+Z"; onActivated: account.zap(actionPost) }
    component CarouselKey: CommandKey {
        required property int direction
        readonly property Photos strip: win.focusedCell?.post?.pictures ?? null
        enabled: win.picked && !!strip?.paging
        onActivated: strip.choose(strip.currentIndex + direction)
    }
    CarouselKey { sequence: "Shift+Left"; direction: -1 }
    CarouselKey { sequence: "Shift+Right"; direction: 1 }
    NoteKey {
        sequence: "M"
        applicable: enabled && win.hasPhoto()
        onActivated: win.openSelectedPhoto()
    }
    function hasPhoto() {
        return !!tile || !!current.photos?.length || !!current.catalog
            || !!focusedCell?.post?.previewPhoto()
            || [current.reference, ...(current.quotes || [])].some(item => item?.galleryPhotos?.length)
    }
    NoteKey {
        sequence: "F"
        applicable: enabled && (!!(playback.current && !playback.current.audioOnly) || win.hasPhoto()
            || !!(win.focusedCell?.post?.firstLink() || current.project?.url || current.highlight?.url
                  || current.source || current.quotes?.length))
        autoRepeat: false
        onActivated: {
            const clip = playback.current
            if (clip && !clip.audioOnly) { playback.expand(clip); return }
            win.openSelectedPhoto()
            if (gallery.visible) return
            const link = win.focusedCell?.post?.firstLink() || win.current.project?.url
                || win.current.highlight?.url || win.current.source
            if (link) win.openTextLink(link)
            else if (win.current.quotes?.length) win.openQuote(win.current.quotes[0])
        }
    }
    function openSelectedPhoto() {
        if (tile) { openGrid(); return }
        if (current.catalog) {
            const images = current.catalog.app ? current.catalog.screenshots : current.catalog.emojis.map(item => item.image)
            showCatalog(current, images)
        } else if (current.photos?.length) showAlbum(current, focusedCell?.photoIndex || 0)
        else if (!win.focusedCell?.post?.openPreviewPhoto()) {
            const card = [current.reference, ...(current.quotes || [])].find(item => item?.galleryPhotos?.length)
            if (card) {
                const at = focusedCell?.post?.pictures?.currentIndex || 0
                quoteAlbum(card, current.id, card.galleryPhotos[at] || card.galleryPhotos[0])
            }
        }
    }
    NoteKey { sequence: "B"; applicable: !!bookmarkId(current); onActivated: if (bookmarkId(current)) backend.bookmark(bookmarkId(current)) }
    NoteKey { sequence: "Y"; onActivated: copy(current.id, false) }
    NoteKey { sequence: "Shift+Y"; onActivated: copy(current.author, true) }

    property string actionsFor: ""
    property PersonStrip personControls
    readonly property var revealedPerson: personControls?.visible ? personControls.person : null
    readonly property color moderation: theme.light ? "#a83838" : "#f1a4a4"
    readonly property string profileToken: pane.profileToken
    readonly property string actionToken: profilePage ? profileToken : current.id || ""
    readonly property var actionPerson: profilePage ? backend.profile : current
    function eligible(person) {
        return backend.loggedIn && !!person?.author && person.author !== account.pubkey
    }
    function togglePerson(token, person) {
        actionsFor = (eligible(person) || canDelete(person)) && actionsFor !== token ? token : ""
    }
    function reportPerson(person) {
        if (!eligible(person)) return
        actionsFor = ""
        account.report({author: person.author, name: person.name || person.author, avatar: person.avatar || ""})
    }
    function following(key) { return listEdits.following.includes(key) }
    function isMuted(key) { return !!backend.profile.muted?.includes(key) }
    function editPerson(person, mute) {
        const key = person.author
        if (!key || key === account.pubkey) return
        if (mute) {
            listEdits.enqueue(10000, "p", key, !isMuted(key), person.name || key)
        } else listEdits.enqueue(3, "p", key, !following(key), person.name || key)
    }
    function followHere() {
        if (revealedPerson) return editPerson(revealedPerson, false)
        if (hashtag) account.editList(10015, "t", hashtag, !tagFollowed, "#" + hashtag)
        else if (profilePage) editPerson(backend.profile, false)
        else if (picked) editPerson(current, false)
    }
    function muteSelection(note, passage, editor) {
        const phrase = backend.mutePhrase(passage, note?.muteBody || "", note?.muteTitle || "")
        if (!phrase) {
            notify(passage.length > 256 ? qsTr("Select up to 256 characters")
                : qsTr("Select a word or phrase from the original post."))
            return
        }
        if (listEdits.enqueue(10000, "word", phrase, true, phrase))
            editor?.deselect()
    }
    function muteHere() {
        if (revealedPerson) return editPerson(revealedPerson, true)
        const post = focusedCell?.post
        if (post?.selection) muteSelection(post.selectionRow, post.selection, post.selectedEditor)
        else if (profilePage) editPerson(backend.profile, true)
        else if (picked) editPerson(current, true)
    }
    function canDelete(row) {
        return backend.loggedIn && !!row?.original && !row.zapTarget && !row.gap && row.author === account.pubkey && [1, 20, 1111].includes(row.kind)
    }
    TranslationSheet {
        id: translation
        panel: win.panel
        blue: win.blue
        ink: win.ink
        onNotice: message => win.notify(message, true)
    }
    PassageMenu {
        id: passageMenu
        panel: win.panel
        blue: win.blue
        onMute: (note, selection, editor) => win.muteSelection(note, selection, editor)
        onMore: (note, selection) => postMenu.openFor(note, true, selection)
        onReply: (note, selection) => account.reply(note, selection)
        onQuote: note => account.quote(note)
        onCopied: win.notify(qsTr("Copied"))
        onTranslate: (note, selection) => translation.request(note, selection)
    }
    // Reference actions belong to the page, even when J/K selects a reply.
    readonly property var detailNote: backend.threadNote
    readonly property string publicPointer: pane.publicPointer
    readonly property string shareLink: !publicPointer || !backend.loggedIn ? ""
        : (!profilePage && detailNote.kind === 1621 ? "https://gitworkshop.dev/" : "https://njump.to/") + publicPointer
    readonly property string shareTitle: profilePage ? qsTr("Share profile") : qsTr("Share note")
    function copyReference(web) {
        if (!publicPointer) return
        backend.copySelection(web ? shareLink : profilePage ? publicPointer : "nostr:" + publicPointer)
        notify(web ? qsTr("Share link copied") : qsTr("Copied"))
    }
    function referenceActions() {
        if (!publicPointer) return
        bar.fraction = 1
        referenceMenu.open()
    }
    onPublicPointerChanged: if (referenceMenu?.visible) referenceMenu.close()
    component ReferenceKey: CommandKey { enabled: win.reading && !!win.publicPointer; autoRepeat: false }
    ReferenceKey { sequence: "Alt+M"; onActivated: win.referenceActions() }
    ReferenceKey { sequence: "Ctrl+Shift+S"; onActivated: appPicker.share() }
    ReferenceKey { sequence: "Alt+L"; onActivated: win.copyReference(true) }
    ReferenceKey { sequence: "Ctrl+Shift+Y"; onActivated: win.copyReference(false) }
    ReferenceKey { sequence: "Alt+O"; onActivated: appPicker.show() }
    Connections {
        target: streamCache
        function onVideoAborted(key) {
            if (appPicker.requested === key) appPicker.requested = ""
        }
    }
    AppPicker {
        id: appPicker
        webLink: win.shareLink
        shareTitle: win.shareTitle
        onCopyLink: win.copyReference(true)
        uri: !backend.loggedIn ? "" : gallery.visible ? "image:" + gallery.current
            : playback.fullscreen ? "video:" + playback.pinned.token
            : win.publicPointer ? "nostr:" + win.publicPointer : ""
        onPrepareFile: {
            if (gallery.visible) backend.openPhoto(gallery.current)
            else if (playback.fullscreen) streamCache.openVideo(playback.pinned.token)
        }
        panel: win.panel
        ink: win.ink
        accent: win.blue
        onNotice: message => win.notify(message)
    }
    component ReferenceItem: MenuItem {
        id: actionItem
        background: Rectangle {
            radius: 12
            color: win.blue
            opacity: actionItem.highlighted ? 0.16 : actionItem.hovered ? 0.08 : 0
        }
    }
    Menu {
        id: referenceMenu
        parent: moreReference
        x: win.rtl ? 0 : moreReference.width - width
        y: moreReference.height
        width: Math.min(310, win.width - 24)
        modal: true
        dim: false
        background: Rectangle { radius: 16; color: win.panel; border.color: win.wash }
        ReferenceItem {
            visible: translation.eligible(win.detailNote)
            height: visible ? implicitHeight : 0
            icon.source: "qrc:/icons/translate.svg"
            enabled: visible && (!translations.pending || translations.pending === win.detailNote.id)
            text: translations.pending && translations.pending === win.detailNote.id ? qsTr("Cancel translation")
                : translations.revision && translations.text(win.detailNote.id || "") ? qsTr("Show original") : qsTr("Translate offline")
            onTriggered: translation.request(win.detailNote)
        }
        ReferenceItem {
            visible: !!win.detailNote.canRebroadcast
            height: visible ? implicitHeight : 0
            icon.source: "qrc:/icons/rebroadcast.svg"
            enabled: visible && !backend.rebroadcasting
            text: qsTr("Rebroadcast")
            onTriggered: backend.rebroadcast()
        }
        ReferenceItem {
            icon.source: "qrc:/icons/copy.svg"
            text: win.profilePage ? qsTr("Copy npub") : qsTr("Copy Nostr reference")
            onTriggered: win.copyReference(false)
        }
        ReferenceItem {
            icon.source: "qrc:/icons/external.svg"
            text: qsTr("Open in another Nostr app")
            onTriggered: appPicker.show()
        }
    }
    Menu {
        id: postMenu
        property string passage: ""
        onClosed: Qt.callLater(() => { if (!postMenu.visible) postMenu.passage = "" })
        property var row: ({})
        width: passage ? 282 : 234
        background: Rectangle { radius: 16; color: win.panel; border.color: win.wash }
        function openFor(note, centered = false, selection = "") {
            if (note.gap) return
            passage = selection.trim()
            row = note
            if (centered) popup((win.width - width) / 2, (win.height - implicitHeight) / 2)
            else popup()
        }
        MenuItem { enabled: win.canAct(postMenu.row); text: qsTr("Reply"); onTriggered: account.reply(postMenu.row, postMenu.passage) }
        MenuItem { enabled: win.canAct(postMenu.row); text: qsTr("Quote post"); onTriggered: account.quote(postMenu.row) }
        MenuItem { enabled: win.canAct(postMenu.row); text: qsTr("Note activity"); onTriggered: engagement.show(postMenu.row, "") }
        MenuItem { enabled: win.canAct(postMenu.row); text: postMenu.row.ownRepost ? qsTr("Undo repost") : qsTr("Repost"); onTriggered: account.repost(postMenu.row) }
        MenuItem {
            visible: translation.eligible(postMenu.row, postMenu.passage)
            height: visible ? implicitHeight : 0
            icon.source: "qrc:/icons/translate.svg"
            enabled: !translations.pending || translations.pending === postMenu.row.id
            text: translations.pending && translations.pending === postMenu.row.id ? qsTr("Cancel translation")
                : postMenu.passage ? qsTr("Translate selection offline")
                : translations.revision && translations.text(postMenu.row.id || "") ? qsTr("Show original") : qsTr("Translate offline")
            onTriggered: translation.request(postMenu.row, postMenu.passage)
        }
        MenuItem { text: qsTr("Copy note link"); onTriggered: win.copy(postMenu.row.id, false) }
        MenuItem {
            enabled: !!win.bookmarkId(postMenu.row)
            text: postMenu.row.saved ? qsTr("Remove bookmark") : qsTr("Save locally")
            onTriggered: backend.bookmark(win.bookmarkId(postMenu.row))
        }
        MenuItem {
            visible: !!postMenu.row.author && postMenu.row.author !== account.pubkey
            height: visible ? implicitHeight : 0
            enabled: !listEdits.pendingFollows.includes(postMenu.row.author)
            text: win.following(postMenu.row.author) ? qsTr("Unfollow author") : qsTr("Follow author")
            onTriggered: win.editPerson(postMenu.row, false)
        }
        MenuItem {
            visible: !!postMenu.row.author && postMenu.row.author !== account.pubkey
            height: visible ? implicitHeight : 0
            text: win.isMuted(postMenu.row.author) ? qsTr("Unmute author") : qsTr("Mute author")
            onTriggered: win.editPerson(postMenu.row, true)
        }
        MenuItem {
            visible: win.eligible(postMenu.row)
            height: visible ? implicitHeight : 0
            text: qsTr("Report account")
            onTriggered: win.reportPerson(postMenu.row)
        }
        MenuItem {
            visible: win.canDelete(postMenu.row)
            height: visible ? implicitHeight : 0
            text: qsTr("Show delete control")
            onTriggered: win.actionsFor = postMenu.row.id
        }
    }

    component Attribution: AbstractButton {
        id: byline
        required property var people
        readonly property string label: {
            if (!people.length) return ""
            if (people.length === 1) return qsTr("Reposted by %1").arg(people[0].name)
            if (people.length === 2) return qsTr("Reposted by %1 and %2").arg(people[0].name).arg(people[1].name)
            return qsTr("Reposted by %1, %2 and %3 more").arg(people[0].name).arg(people[1].name).arg(people.length - 2)
        }
        visible: people.length > 0
        implicitHeight: 24
        focusPolicy: Qt.NoFocus
        Accessible.name: label
        onClicked: sources.show(people, false)
        contentItem: RowLayout {
            spacing: 8
            ControlsImpl.IconImage {
                source: "qrc:/icons/repost.svg"
                sourceSize: Qt.size(16, 16)
                color: byline.hovered ? win.blue : win.muted
            }
            Text {
                Layout.fillWidth: true
                text: byline.people.slice(0, 2).map(person => person.name).join(", ")
                    + (byline.people.length > 2 ? " +" + (byline.people.length - 2) : "")
                textFormat: Text.PlainText
                color: byline.hovered ? win.blue : win.muted
                font.pixelSize: win.unit * 0.86
                elide: Text.ElideRight
            }
        }
    }

    component ActivityCount: ToolButton {
        id: counter
        required property var note
        required property string category
        required property string label
        property bool activeTint: false
        readonly property string value: {
            if (category === "zaps") return String(note.zapSats || "")
            let count = note[category] || 0
            if (category === "reposts")
                count += Number(account.repostPreview(note)) - Number(!!note.ownRepost)
            return count > 0 ? String(count) : ""
        }
        visible: !!value && !(category === "reactions" && value === "1" && account.reactionPreview(note).ownReaction)
        text: value
        Layout.preferredWidth: Math.min(contentItem.implicitWidth + 8, category === "zaps" ? 90 : 42)
        Layout.minimumWidth: 18
        Layout.preferredHeight: 36
        padding: 0
        focusPolicy: Qt.NoFocus
        Accessible.name: value + " " + label
        ToolTip.text: Accessible.name + " (E)"
        ToolTip.visible: hovered
        ToolTip.delay: 350
        contentItem: Text {
            text: counter.value
            font.pixelSize: win.unit * 0.8
            color: counter.hovered || counter.activeTint ? win.blue : win.muted
            verticalAlignment: Text.AlignVCenter
            horizontalAlignment: Text.AlignLeft
            elide: Text.ElideRight
        }
        onClicked: engagement.show(note, category)
    }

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

    component ComposeButton: IconButton {
        id: feather
        required property bool picture
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        width: 48; height: 48
        background: Rectangle {
            radius: height / 2
            color: feather.hovered ? win.wash : win.panel
        }
        glyph: picture ? "photo" : "compose"
        hint: picture ? qsTr("Post a photo") : qsTr("Write a note")
        icon.source: picture ? "qrc:/icons/photo.svg" : "qrc:/feather-desktop.svg"
        icon.color: picture ? win.blue : "transparent"
        icon.width: 28; icon.height: 28
        Image {
            visible: feather.picture
            x: 25; y: 21
            source: "qrc:/feather-desktop.svg"
            sourceSize: Qt.size(19, 19)
        }
    }

    component LanguageButton: Loader {
        id: control
        required property var row
        required property bool showing
        readonly property bool waiting: !!translations.pending && translations.pending === row.id
        active: !row.notification && (waiting || (!!translations.revision && translations.has(row.id)))
        visible: active
        Layout.preferredWidth: 30
        Layout.preferredHeight: 30
        sourceComponent: IconButton {
            glyph: "translate"
            icon.width: 18
            icon.height: 18
            icon.color: control.waiting ? "transparent" : control.showing || hovered ? win.blue : win.muted
            hint: control.waiting ? qsTr("Cancel translation") : control.showing ? qsTr("Show original") : qsTr("Translate offline")
            onClicked: translation.request(control.row)
            BusyIndicator {
                anchors.centerIn: parent
                width: 20
                height: 20
                visible: control.waiting
                running: visible
            }
        }
    }

    component ProfileAction: IconButton {
        width: win.width / win.columnCount < 520 ? 36 : 42
        height: 40
        tint: win.blue
    }

    component ArticleHeader: Item {
        id: byline
        required property ListView viewport
        required property var note
        required property string token
        required property Item delegateItem
        property bool translated: false
        property bool embedded: false
        property bool reader: false
        // Absolute dates and moderation buttons can both be wider than
        // the name. Keep the two times together below the author if needed.
        readonly property bool wrap: width < 140 + times.implicitWidth + (strip.visible ? strip.width + 12 : 0)
        implicitHeight: author.height + (wrap ? times.height + 4 : 0)
        RowLayout {
            id: author
            width: Math.max(0, byline.width - (byline.wrap ? 0 : times.width + 8))
            height: byline.reader ? 48 : 36
            spacing: 12
            Avatar {
                Layout.preferredWidth: 36
                Layout.preferredHeight: 36
                person: byline.note
                PersonTap { token: byline.token; person: byline.note; onOpen: win.go("profile", byline.note.author) }
            }
            PersonStrip { id: strip; viewport: byline.viewport; token: byline.token; person: byline.note }
            AuthorName {
                viewport: byline.viewport
                person: byline.note
                token: byline.token
                font.pixelSize: win.unit * 0.94
            }
        }
        RowLayout {
            id: times
            anchors.right: parent.right
            y: byline.wrap ? author.height + 4 : (author.height - height) / 2
            spacing: 8
            LanguageButton { row: byline.note; showing: byline.translated; visible: active && !byline.embedded }
            ReadingTime { minutes: byline.note.minutes || 0; tint: win.muted }
            NoteTimestamp {
                viewport: byline.viewport
                delegateItem: byline.delegateItem
                foreground: win.reading
                seconds: byline.note.time || 0
                eventId: byline.note.id || ""
                font.pixelSize: win.unit * 0.82
            }
        }
    }

    component ReaderQuote: QuoteCard {
        invoicePayments: invoices
        invoiceView: viewport
        accent: win.blue
        id: quote
        required property ListView viewport
        carousel: !!entry.expandedQuote && preferences.carousel
        required property var columnPane
        rememberedUrl: columnPane.photoSelections[entry.id] || ""
        galleryNote: columnPane.selected ? gallery.note.id || "" : ""
        galleryUrl: gallery.current
        onPhotoSelected: url => columnPane.rememberPhoto(entry.id, url)
        required property string ownerToken
        color: win.wash
        unit: win.unit
        controller: playback
        previews: preferences.linkPreviews
        property bool bookmark: false
        onActivated: bookmark ? win.openBookmark(entry) : win.openQuote(entry)
        onNavigate: key => win.openReference(key)
        onProfile: key => win.go("profile", key)
        onLink: url => win.openTextLink(url)
        onOpenGallery: url => win.quoteAlbum(entry, ownerToken, url)
        onCopied: win.notify(qsTr("Copied"))
        articleHeading: ArticleHeader {
            viewport: quote.viewport
            note: quote.entry
            token: quote.ownerToken + "/" + quote.entry.id
            delegateItem: quote.delegateItem
            embedded: true
        }
        heading: RowLayout {
            id: quoteHeading
            readonly property string token: quote.ownerToken + "/" + quote.entry.id
            Avatar {
                Layout.preferredWidth: 36
                Layout.preferredHeight: 36
                person: quote.entry
                PersonTap {
                    token: quoteHeading.token
                    person: quote.entry
                    onOpen: win.go("profile", quote.entry.author)
                }
            }
            PersonStrip { viewport: quote.viewport; token: parent.token; person: quote.entry }
            AuthorName {
                viewport: quote.viewport
                person: quote.entry
                token: quoteHeading.token
            }
            NoteTimestamp {
                viewport: quote.viewport
                delegateItem: quote.delegateItem
                foreground: win.reading
                seconds: quote.entry.time || 0
                eventId: quote.entry.id || ""
            }
        }
    }

    component AuthorName: Text {
        id: by
        required property ListView viewport
        required property var person
        required property string token
        Layout.fillWidth: true
        Layout.minimumWidth: 0
        text: person.name || ""
        textFormat: Text.PlainText
        color: win.ink
        font.weight: Font.DemiBold
        elide: Text.ElideRight
        Accessible.role: Accessible.Link
        Accessible.name: qsTr("Open %1’s profile").arg(text)
        Accessible.onPressAction: {
            // Assistive actions bypass the mouse press that selects a column.
            if (!win.readerAvailable) return
            const slot = win.columnFeeds.findIndex((feed, i) => win.paneAt(i)?.feed === viewport)
            if (slot < 0) return
            win.activateColumn(slot)
            win.go("profile", person.author)
        }
        PersonTap { token: by.token; person: by.person; onOpen: win.go("profile", by.person.author) }
    }

    component PersonTap: TapHandler {
        required property string token
        required property var person
        signal open()
        gesturePolicy: TapHandler.ReleaseWithinBounds
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onTapped: (point, button) => {
            if (button === Qt.RightButton) win.togglePerson(token, person)
            else { win.actionsFor = ""; open() }
        }
    }

    component Compact: IconButton {
        implicitWidth: 34
        implicitHeight: 34
        padding: 5
        opacity: enabled ? 1 : 0.5
    }

    component AvatarAction: Compact {
        id: action
        required property int diameter
        required property color fill
        implicitWidth: diameter
        implicitHeight: diameter
        padding: Math.min(5, (diameter - 22) / 2)
        icon.width: 22
        icon.height: 22
        background: Rectangle {
            radius: height / 2
            color: action.fill
            border.color: action.hovered ? action.tint : "transparent"
        }
    }

    component PersonStrip: Row {
        id: strip
        required property ListView viewport
        required property var person
        required property string token
        property bool alert: false
        property bool profile: false
        property int diameter: profile ? 56 : 36
        readonly property color subdued: theme.light ? "#ffdad6" : "#643033"
        readonly property bool own: win.canDelete(person)
        visible: viewport === win.list && win.actionsFor === token && (own || win.eligible(person))
        function registerControls() {
            if (visible) win.personControls = strip
            else if (win.personControls === strip) win.personControls = null
        }
        Component.onCompleted: registerControls()
        onVisibleChanged: registerControls()
        opacity: visible ? 1 : 0
        Behavior on opacity { enabled: win.animate; NumberAnimation { duration: 130 } }
        HoldAction {
            visible: strip.own
            enabled: win.reading && !account.busy
            width: 40
            height: width
            actionKey: strip.token
            glyph: "trash"
            label: qsTr("Hold to request deletion")
            tint: win.moderation
            onConfirmed: {
                if (!strip.own || !win.reading || account.busy) return
                win.actionsFor = ""
                account.removePost(strip.person)
            }
        }
        spacing: 2
        AvatarAction {
            diameter: strip.diameter
            visible: !strip.own
            readonly property bool active: win.following(strip.person.author)
            enabled: !listEdits.pendingFollows.includes(strip.person.author)
            glyph: !enabled ? "hourglass" : active ? "person-check" : "person-add"
            hint: active ? qsTr("Unfollow") : qsTr("Follow")
            tint: win.blue
            fill: theme.light ? "#e1f2fc" : "#203846"
            onClicked: win.editPerson(strip.person, false)
        }
        AvatarAction {
            diameter: strip.diameter
            visible: !strip.own
            glyph: "report-flag"
            hint: qsTr("Report account")
            tint: win.moderation
            fill: strip.subdued
            onClicked: win.reportPerson(strip.person)
        }
        AvatarAction {
            diameter: strip.diameter
            visible: !strip.own && (strip.alert || strip.profile)
            readonly property bool active: win.isMuted(strip.person.author)
            glyph: "muted-person"
            hint: active ? qsTr("Unmute") : qsTr("Mute")
            enabled: !listEdits.pendingMutes.includes(strip.person.author)
            tint: active ? (theme.light ? "#ffffff" : "#601415") : win.moderation
            fill: active ? win.moderation : strip.subdued
            onClicked: {
                if (!strip.profile) win.actionsFor = ""
                win.editPerson(strip.person, true)
            }
        }
    }

    // A held click or a recycled row must never publish or pay on release.
    component NoteButton: IconButton {
        required property string targetId
        property string pressedNote: ""
        signal activate()
        onPressed: pressedNote = targetId
        onPressAndHold: pressedNote = ""
        onClicked: if (pressedNote && pressedNote === targetId) activate()
    }

    component SocialButton: NoteButton {
        id: social
        required property ListView viewport
        required property Item row
        property string progress: ""
        required property bool pending
        required property bool publishing
        readonly property string deliveryLabel: (delivery.item as DeliveryIndicator)?.label || ""
        Accessible.description: deliveryLabel
        ToolTip.text: deliveryLabel ? hint + " · " + deliveryLabel : hint
        Loader {
            id: delivery
            active: social.pending
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            sourceComponent: DeliveryIndicator {
                badge: true
                progress: social.progress
                row: social.row
                viewport: social.viewport
                publishing: social.publishing
                foreground: win.reading
                tint: win.muted
            }
        }
    }

    Loader {
        id: startup
        anchors.fill: parent
        z: 11
        active: win.returning
        sourceComponent: SignerFlight {
            color: win.color
            ink: win.muted
            animate: win.animate
            pending: account.resuming
            connected: !!account.pubkey
            onCancel: account.cancelResume()
            onFinished: startup.active = false
        }
    }

    Loader {
        anchors.fill: parent
        z: 10
        active: win.introducing
        sourceComponent: WelcomeFlight {
            LayoutMirroring.enabled: win.rtl
            LayoutMirroring.childrenInherit: true
            available: win.unobstructed
            signedIn: backend.loggedIn
            animate: win.animate
            color: win.color
            ink: win.ink
            panel: win.panel
            tint: win.blue
            rail: win.rail
            discovered: backend.profile.categories || []
            onLogin: account.showAccount()
            onReveal: page => win.selectFeed(page)
            onDismissed: showSearch => {
                preferences.feedHintSeen = true
                preferences.welcomed = true
                if (showSearch) win.selectFeed("search")
            }
        }
    }

    Item {
        anchors.fill: parent
        enabled: !win.introducing && !startup.active
        LayoutMirroring.enabled: win.rtl
        LayoutMirroring.childrenInherit: true
        // A signed-out tab only changes the local prompt. It never visits a
        // reader route, starts profile search or reads a previous account.
        Item {
            id: signedOut
            visible: !backend.loggedIn && !win.introducing
            width: Math.min(parent.width - 16, 704)
            anchors.horizontalCenter: parent.horizontalCenter
            height: parent.height
            property string tab: "home"
            readonly property bool gutters: win.width >= width + 140
            readonly property bool ready: visible && win.quiet
            onVisibleChanged: tab = "home"
            Shortcut { enabled: signedOut.ready; sequences: ["1", "Home", "Escape"]; onActivated: signedOut.tab = "home" }
            Shortcut { enabled: signedOut.ready; sequence: "2"; onActivated: signedOut.tab = "photos" }
            Shortcut { enabled: signedOut.ready; sequence: "3"; onActivated: signedOut.tab = "notifications" }
            Shortcut { enabled: signedOut.ready; sequence: "5"; onActivated: signedOut.tab = "videos" }
            Shortcut { enabled: signedOut.ready; sequences: ["/", "Ctrl+F"]; onActivated: signedOut.tab = "search" }
            Shortcut { enabled: signedOut.ready; sequences: ["[", "Left"]; onActivated: lockedFeeds.move(-1) }
            Shortcut { enabled: signedOut.ready; sequences: ["]", "Right"]; onActivated: lockedFeeds.move(1) }
            Shortcut { enabled: signedOut.ready; sequence: "Ctrl+Tab"; onActivated: lockedFeeds.cycle(1) }
            Shortcut { enabled: signedOut.ready; sequence: "Ctrl+Shift+Tab"; onActivated: lockedFeeds.cycle(-1) }
            IconButton {
                id: lockedAccount
                width: 48; height: 48
                y: 8
                anchors.right: parent.right
                anchors.rightMargin: signedOut.gutters ? -58 : 16
                glyph: "login"
                tint: win.blue
                hint: qsTr("Connect your signer")
                icon.width: 24; icon.height: 24
                background: Rectangle {
                    anchors.centerIn: parent
                    width: 40; height: 40; radius: 20
                    color: win.color
                    border.width: 2
                    border.color: lockedAccount.hovered ? win.blue : win.rail
                }
                onClicked: account.showAccount()
            }
            Column {
                anchors.centerIn: parent
                width: parent.width - 24
                spacing: 12
                ControlsImpl.IconImage {
                    anchors.horizontalCenter: parent.horizontalCenter
                    source: "qrc:/icons/" + (lockedFeeds.feeds[lockedFeeds.index]?.[1] || "birdhouse") + ".svg"
                    sourceSize: Qt.size(40, 40)
                    color: win.muted
                }
                Button {
                    objectName: "signin"
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: Math.min(parent.width, implicitWidth)
                    text: signedOut.tab === "notifications" ? qsTr("Log in to see your notifications")
                        : signedOut.tab === "photos" ? qsTr("Log in to see photos")
                        : signedOut.tab === "videos" ? qsTr("Log in to see videos")
                        : signedOut.tab === "search" ? qsTr("Log in to search")
                        : qsTr("Connect your signer")
                    flat: true
                    Material.foreground: win.muted
                    font.capitalization: Font.MixedCase
                    onClicked: account.showAccount()
                }
                Row {
                    visible: !!shares.pendingLink
                    anchors.horizontalCenter: parent.horizontalCenter
                    spacing: 6
                    Label {
                        anchors.verticalCenter: parent.verticalCenter
                        color: win.muted
                        text: qsTr("Nostr link waiting")
                    }
                    ToolButton {
                        icon.source: "qrc:/icons/close.svg"
                        icon.color: win.muted
                        Accessible.name: qsTr("Discard Nostr link")
                        ToolTip.visible: hovered
                        ToolTip.text: Accessible.name
                        onClicked: shares.pendingLink = ""
                    }
                }
                Row {
                    visible: shares.waiting.length > 0
                    anchors.horizontalCenter: parent.horizontalCenter
                    spacing: 6
                    Label {
                        anchors.verticalCenter: parent.verticalCenter
                        color: win.muted
                        text: shares.waiting.length === 1 ? qsTr("One file waiting")
                            : qsTr("%1 files waiting").arg(shares.waiting.length)
                    }
                    ToolButton {
                        icon.source: "qrc:/icons/close.svg"
                        icon.color: win.muted
                        Accessible.name: qsTr("Discard shared files")
                        ToolTip.visible: hovered
                        ToolTip.text: Accessible.name
                        onClicked: shares.discard()
                    }
                }
            }
            FeedSelector {
                id: lockedFeeds
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 10
                mainFeed: true
                page: signedOut.tab
                discovered: []
                profile: false
                animate: win.animate
                tint: win.blue
                secondary: win.blue
                color: win.panel
                onNavigate: page => signedOut.tab = page
                onReturnToPosts: signedOut.tab = "home"
            }
            ComposeButton {
                anchors.rightMargin: signedOut.gutters ? -62 : 12
                anchors.bottomMargin: signedOut.gutters ? 80 : 6
                picture: signedOut.tab === "photos"
                hint: qsTr("Connect your signer")
                onClicked: account.showAccount()
            }
        }
        ScrollBar {
            id: deckBar
            visible: win.columnCount > 1 && win.lastStart > 0
            z: 12
            anchors.bottom: parent.bottom
            width: parent.width
            orientation: Qt.Horizontal
            size: win.columnCount / Math.max(1, win.order.length)
            policy: ScrollBar.AlwaysOn
            active: hovered || pressed || snap.running || settle.running
            opacity: active ? 1 : 0.42
            Binding on position {
                when: !deckBar.pressed
                value: win.deckPosition / Math.max(1, win.order.length)
                restoreMode: Binding.RestoreNone
            }
            onPressedChanged: if (pressed) snap.stop(); else snap.restart()
            onPositionChanged: if (pressed) win.scrollDeck(position * win.order.length)
        }
        Loader { id: primary; readonly property int slot: 0; sourceComponent: readerPane }
        Repeater {
            id: neighbors
            model: primary.item ? 2 * win.paneAt(0).tabs.all.length - 1 : 0
            Loader {
                required property int index
                readonly property int slot: index + 1
                active: slot < win.columnFeeds.length && win.order.includes(win.columnFeeds[slot])
                sourceComponent: readerPane
            }
        }
    }

    Component {
        id: readerPane
        Item {
            id: lane
            onXChanged: Qt.callLater(playback.plan)
            readonly property var host: parent
            readonly property int slot: host?.slot ?? 0
            readonly property var view: backend.column(slot)
            readonly property bool selected: win.columnIndex === slot
            readonly property bool multiple: win.columnCount > 1 || win.columnExpanded
            readonly property bool draggingDeck: multiple && touchSwipe.active
            readonly property bool gutters: !multiple && win.width >= width + 140
            readonly property string baseFeed: win.columnFeeds[slot] || "home"
            property int sourceOffset: 0
            readonly property string detailSource: baseFeed.startsWith("detail/") ? baseFeed.slice(7) : ""
            readonly property real offset: win.order.indexOf(baseFeed) - win.deckPosition
            readonly property real available: win.width / win.columnCount
            visible: backend.loggedIn && offset > -1 && offset < win.columnCount
            readonly property bool wideGrid: win.columnExpanded && selected && view.mode === "photos"
            readonly property int tileCount: wideGrid ? Math.max(3, Math.floor(width / 125)) : 3
            function resizeGrid() {
                if (view) view.setGridColumns(tileCount)
            }
            onTileCountChanged: Qt.callLater(resizeGrid)
            onWideGridChanged: Qt.callLater(list.reportFocus)
            Component.onCompleted: resizeGrid()
            width: Math.floor(wideGrid ? available - 16 : Math.min(available - 16, 704))
            x: Math.round((win.rtl ? win.columnCount - offset - 1 : offset) * available + (available - width) / 2)
            height: win.height
            // A delegate may disappear while its gallery or thread stays open.
            // URLs survive reordering when another attachment finishes loading.
            property var photoSelections: ({})
            function rememberPhoto(id, url) {
                if (!id || !url || photoSelections[id] === url) return
                const selections = Object.assign({}, photoSelections)
                delete selections[id]
                selections[id] = url
                const keys = Object.keys(selections)
                if (keys.length > 64) delete selections[keys[0]]
                photoSelections = selections
            }
            property var pendingPhoto
            function threadPhoto() {
                if (pendingPhoto) return pendingPhoto
                const row = view.threadNote
                if (!row.photos?.length) return undefined
                const url = selected && gallery.visible && gallery.note.id === row.id
                    ? gallery.current : photoSelections[row.id]
                const index = url ? row.photos.indexOf(url) : 0
                return index >= 0 ? {id: row.id, index} : undefined
            }
            function restorePhoto(saved) {
                if (!saved.live) pendingPhoto = saved.photo
                if (!pendingPhoto) return
                const row = view.threadNote
                if (!row.id) return
                if (row.id === pendingPhoto.id) rememberPhoto(row.id, row.photos?.[pendingPhoto.index])
                pendingPhoto = undefined
            }
            property var history: []
            property var restore: null
            property var places: ({})
            // Keep expansions local even if two feeds show the same note.
            property var unfolded: []
            function toggleProse(id) {
                unfolded = unfolded.includes(id) ? unfolded.filter(key => key !== id)
                    : [...unfolded.slice(-63), id]
            }
            property int gridColumn: 0
            property bool keyboard: false
            readonly property bool tracker: view.mode === "repository"
            readonly property string repository: tracker ? view.target.split("/").slice(2).join("/") : ""
            readonly property string issueFilter: tracker ? view.target.split("/")[0] : "all"
            readonly property int issueCount: tracker ? Number(view.target.split("/")[1]) : 100
            readonly property bool profilePage: view.mode !== "thread" && view.mode !== "search"
                && /^[a-f0-9]{64}$/.test(view.target)
            readonly property string profileToken: "profile/" + view.target
            readonly property string hashtag: view.target.startsWith("#") && view.mode !== "search"
                ? view.target.slice(1).split(" ")[0] : ""
            readonly property string topicAuthor: hashtag ? view.target.split(" ")[1] || "" : ""
            readonly property bool tagFollowed: !!hashtag && !!view.profile.hashtags?.includes(hashtag)
            readonly property bool lookup: view.mode === "lookup"
            readonly property string publicPointer: profilePage ? backend.npub(view.target) : view.threadNote.pointer || ""
            readonly property string expandedId: selected ? win.expandedId : ""
            readonly property ReaderState details: ReaderState {
                view: lane.view
                rows: list.count
            }
            property alias feed: list
            property alias toolbar: bar
            property alias footer: categories
            property alias hintBubble: feedHint
            property alias tabs: selector
            property alias moreButton: moreReference
            property alias dragSource: shareDrag
            property alias composeButton: composeFab
            property alias filters: alerts
            property alias discovery: searchPage
            function reset() {
                list.requesting = false
                history = []
                photoSelections = ({})
                pendingPhoto = undefined
                restore = null
                places = ({})
                unfolded = []
                keyboard = false
                gridColumn = 0
                searchPage.clearSession()
                alerts.query = ""
                bar.fraction = 1
                categories.resetReveal()
            }
            // Select before child controls handle a press. Pass the original
            // event through so one click can open a note in another column.
            MouseArea {
                anchors.fill: parent
                z: 10
                acceptedButtons: Qt.LeftButton | Qt.RightButton | Qt.MiddleButton
                onPressed: mouse => {
                    if (win.readerAvailable) win.activateColumn(lane.slot)
                    mouse.accepted = false
                }
                onWheel: wheel => {
                    if (lane.multiple && win.readerAvailable) {
                        const pixel = wheel.pixelDelta
                        const delta = pixel.x || pixel.y ? pixel : wheel.angleDelta
                        const shifted = wheel.modifiers & Qt.ShiftModifier
                        const horizontal = Math.abs(delta.x) > Math.abs(delta.y)
                        if ((shifted || horizontal) && (shifted || feedSwipe.accepts(wheel.x, wheel.y))) {
                            const amount = horizontal ? delta.x : delta.y
                            const step = pixel.x || pixel.y ? amount / lane.available : amount / 120
                            win.scrollDeck(win.deckPosition + (win.rtl ? step : -step))
                            wheel.accepted = true
                            return
                        }
                    }
                    if (win.readerAvailable) win.activateColumn(lane.slot)
                    wheel.accepted = false
                }
            }
            Rectangle {
                visible: lane.multiple && lane.offset > 0
                x: win.rtl ? parent.width + 7 : -8
                width: 1
                height: parent.height
                color: Qt.alpha(win.rail, 0.6)
            }
            Rectangle {
                visible: lane.multiple && lane.selected
                z: 8
                width: parent.width
                height: 2
                color: win.blue
            }
            function position(live = false) {
                let i = list.indexAt(10, list.contentY + list.cover + 1)
                if (i < 0) i = list.currentIndex
                const first = list.itemAtIndex(i)
                const note = lane.view.get(list.currentIndex)
                const saved = {page: lane.view.mode, arg: lane.view.target, depth: lane.view.profile.pageLimit || 0,
                               pageStart: lane.view.profile.pageStart || "",
                               photo: !live && lane.view.mode === "thread" ? lane.threadPhoto() : undefined,
                               expansion: lane.view.profile.expansion ? {ancestors: lane.view.profile.expansion.ancestors,
                                          branches: Array.from(lane.view.profile.expansion.branches)} : undefined,
                               id: note.grid?.[lane.gridColumn]?.key || note.id || "",
                               first: first ? lane.view.get(i).id || "" : "", offset: first ? list.contentY - first.y : 0,
                               top: list.atYBeginning, toolbar: bar.fraction}
                if (live) {
                    saved.live = true
                    saved.span = lane.view.gridColumns
                    saved.index = list.currentIndex
                    saved.firstIndex = i
                }
                if ((live || lane.view.mode === "thread") && first) {
                    // If the top post disappears, keep the next surviving row
                    // at its measured position instead of jumping to the start.
                    saved.anchors = []
                    for (let j = i; j < list.count; ++j) {
                        const cell = list.itemAtIndex(j)
                        if (!cell || cell.y >= list.contentY + list.height) break
                        const row = lane.view.get(j)
                        saved.anchors.push({id: row.id, offset: list.contentY - cell.y, gap: row.gap || ""})
                    }
                }
                return saved
            }
            Connections {
                target: lane.view
                function onChanged() { win.queueDiscovery(lane.view.profile.mainCategories) }
                function onBeforeUpdate() {
                    if (!lane.restore) {
                        lane.restore = lane.position(true)
                        if (lane.view.mode === "thread") {
                            lane.restore.floorId = list.entryId
                            lane.restore.floorOffset = list.entryOffset
                            const i = lane.view.locate(lane.view.profile.threadId || "")
                            if (i >= 0) list.previousSummary = win.summary(lane.view.get(i))
                        }
                    }
                }
                function onUpdated() {
                    list.requesting = false
                    const saved = lane.restore || {}
                    lane.restorePhoto(saved)
                    bar.fraction = saved.toolbar ?? 1
                    list.forceLayout()
                    const thread = lane.view.mode === "thread"
                    const focus = thread ? lane.view.locate(lane.view.profile.threadId || "") : -1
                    let first = lane.view.locate(saved.first || "")
                    let offset = saved.offset || 0
                    if (saved.anchors) {
                        for (const candidate of saved.anchors) {
                            const index = lane.view.locate(candidate.id)
                            if (index < 0 || (lane.view.get(index).gap || "") !== candidate.gap) continue
                            first = index
                            offset = candidate.offset
                            break
                        }
                    }
                    // Keep a visible card under the reader, even in an idle video
                    // column. Explicit navigation and refresh still start at the top.
                    const anchored = saved.live && first > 0 && !thread && !lane.profilePage
                    const slide = lane.selected && gallery.visible ? gallery.gridKeys[gallery.index] : ""
                    const regrouped = saved.live && saved.span !== lane.view.gridColumns
                    const followTop = !regrouped && saved.live && saved.top && !thread && !lane.keyboard && !slide && !anchored
                    const selected = followTop ? -1 : lane.view.locate(slide || saved.id || "")
                    let i = selected >= 0 ? selected : Math.max(0, focus)
                    if (saved.live && !thread && !followTop && list.count) {
                        if (first < 0) first = Math.max(0, Math.min(saved.firstIndex, list.count - 1))
                        if (selected < 0) i = Math.max(0, Math.min(saved.index, list.count - 1))
                    }
                    lane.gridColumn = lane.view.mode === "photos" && selected >= 0 ? lane.view.photoIndex(slide || saved.id) % lane.view.gridColumns : 0
                    list.currentIndex = list.count ? i : -1
                    // Back establishes a new scroll limit at the saved reading
                    // position. Live snapshots retain it even as row indices change.
                    const floor = thread && saved.floorId ? lane.view.locate(saved.floorId) : -1
                    const returning = thread && !saved.floorId && first >= 0
                    list.setEntry(floor >= 0 ? floor : returning ? first : focus,
                                  floor >= 0 ? saved.floorOffset : returning ? Math.max(0, offset) : 0)
                    const reading = anchored || (saved.live && lane.keyboard && first >= 0)
                    const atTabs = lane.profilePage && saved.top === false && !list.count
                    list.pinHeader = alerts.editing || (!thread && !!saved.top && !reading) || (!list.count && !atTabs)
                    // ListView already follows inserts above a moving viewport.
                    // Repositioning during a flick cancels it on every relay burst.
                    if (saved.live && list.moving) list.pinHeader = false
                    else if (list.pinHeader) list.showBeginning()
                    else if (atTabs) list.showProfileTabs()
                    else {
                        const anchor = first >= 0 ? first : focus >= 0 ? focus : i
                        list.alignRow(anchor, first >= 0 ? offset : -list.cover)
                    }
                    if (regrouped && selected >= 0 && lane.keyboard)
                        Qt.callLater(list.containPhoto)
                    lane.restore = null
                    list.reportFocus()
                    list.previousSummary = ""
                }
            }
            Rectangle {
                id: bar
                property real fraction: 1
                readonly property bool floating: !lane.profilePage && !lane.hashtag && !lane.tracker
                    && lane.view.mode !== "thread" && lane.view.mode !== "search"
                readonly property bool heading: lane.multiple && floating && !lane.lookup && !alerts.visible
                color: floating && !heading ? "transparent" : win.color
                IconButton {
                    anchors.centerIn: parent
                    visible: bar.heading
                    readonly property var tab: selector.all.find(item => item[0] === lane.baseFeed)
                    glyph: tab?.[1] || "birdhouse"
                    hint: tab?.[2] || ""
                    selected: lane.selected
                    background: null
                    Accessible.description: qsTr("Right-click or press Home to return to Posts")
                    Accessible.onToggleAction: win.returnToPosts()
                    RightClick { onTriggered: win.returnToPosts() }
                    onClicked: {
                        win.activateColumn(lane.slot)
                        if (lane.view.mode === "home" && list.atYBeginning && !list.moving)
                            win.refreshFeed()
                        else win.jump(0)
                    }
                }
                y: (fraction - 1) * height
                z: lane.profilePage ? 5 : 3
                onFloatingChanged: if (!floating) categories.resetReveal()
                readonly property string route: lane.view.mode + "/" + lane.view.target
                onRouteChanged: {
                    bar.fraction = lane.restore?.toolbar ?? 1
                    if (lane.selected) win.actionsFor = ""
                }
                width: parent.width
                readonly property bool tabRow: !!lane.hashtag || lane.view.mode === "search"
                readonly property real controlOffset: tabRow ? -categories.height / 2 : lane.tracker ? -22 : 0
                height: tabRow ? 76 + categories.height : lane.tracker ? 120 : floating ? 56 : 76
                RowLayout {
                    visible: lane.tracker
                    width: parent.width - 66
                    x: 54
                    y: 12
                    spacing: 6
                    Label {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        elide: Text.ElideRight
                        font.pixelSize: win.unit * 1.24
                        font.weight: Font.DemiBold
                        textFormat: Text.PlainText
                        text: lane.repository.slice(71)
                    }
                    IconButton {
                        glyph: "bug-report"; hint: qsTr("Report a bug")
                        onClicked: win.newIssue(false)
                    }
                    IconButton {
                        glyph: "feature-request"; hint: qsTr("Suggest a feature")
                        onClicked: win.newIssue(true)
                    }
                }
                Row {
                    visible: lane.tracker
                    x: 22
                    y: 68
                    spacing: 8
                    Repeater {
                        model: [["all", qsTr("All")], ["open", qsTr("Open")], ["closed", qsTr("Closed")]]
                        AbstractButton {
                            id: chip
                            required property var modelData
                            readonly property bool active: lane.issueFilter === modelData[0]
                            width: Math.max(66, chipLabel.implicitWidth + 32)
                            height: 34
                            focusPolicy: Qt.NoFocus
                            Accessible.name: modelData[1]
                            Accessible.checked: active
                            background: Rectangle {
                                radius: 11
                                color: chip.active || chip.hovered ? win.wash : "transparent"
                                border.width: chip.active ? 0 : 1
                                border.color: theme.light ? "#ccdce7" : "#374957"
                            }
                            contentItem: Label {
                                id: chipLabel
                                text: chip.modelData[1]
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                                color: chip.active ? win.blue : win.muted
                            }
                            onClicked: win.browseIssues(modelData[0], lane.issueCount)
                        }
                    }
                }
                Label {
                    visible: !!lane.hashtag
                    anchors.left: parent.left
                    anchors.leftMargin: 58
                    anchors.right: toolbarActions.left
                    anchors.rightMargin: 6
                    y: 10
                    height: 56
                    verticalAlignment: Text.AlignVCenter
                    font.pixelSize: win.unit * 1.14
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                    textFormat: Text.PlainText
                    text: lane.topicAuthor ? qsTr("#%1 by %2").arg(lane.hashtag)
                        .arg(NoticeContext.profileName(lane.topicAuthor, lane.view.profile.topicAuthor?.name))
                        : "#" + lane.hashtag
                    Accessible.role: lane.topicAuthor ? Accessible.Link : Accessible.StaticText
                    Accessible.name: text
                    function openAuthor() {
                        if (!lane.topicAuthor) return
                        win.activateColumn(lane.slot)
                        win.go("profile", lane.topicAuthor)
                    }
                    Accessible.onPressAction: openAuthor()
                    TapHandler { enabled: !!lane.topicAuthor; onTapped: parent.openAuthor() }
                    ToolTip.visible: tagHover.hovered && truncated
                    ToolTip.text: text
                    HoverHandler { id: tagHover }
                }
                Image {
                    visible: !lane.history.length && !lane.profilePage && lane.view.mode !== "thread" && (!bar.floating || lane.gutters)
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.verticalCenterOffset: bar.controlOffset
                    anchors.left: parent.left
                    anchors.leftMargin: bar.floating ? -54 : 8
                    source: "qrc:/feather-desktop.svg"
                    sourceSize: Qt.size(42,42)
                    Rectangle {
                        anchors.fill: parent
                        radius: width / 2
                        color: win.panel
                        z: -1
                    }
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Scroll to top")
                    Accessible.onPressAction: win.jump(0)
                    TapHandler { onTapped: win.jump(0) }
                }
                IconButton {
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.verticalCenterOffset: bar.controlOffset
                    anchors.left: parent.left
                    anchors.leftMargin: bar.floating ? -54 : 0
                    visible: (!bar.floating || lane.gutters) && (!!lane.history.length || lane.profilePage || lane.view.mode === "thread")
                    readonly property bool dismiss: !!lane.detailSource && !lane.history.length
                    glyph: dismiss ? "close" : "back"
                    hint: dismiss ? qsTr("Close") : qsTr("Back")
                    tint: win.blue
                    onClicked: {
                        win.activateColumn(lane.slot)
                        win.back()
                    }
                }
                Label {
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.verticalCenterOffset: bar.controlOffset
                    anchors.left: parent.left
                    anchors.leftMargin: 58
                    width: parent.width - toolbarActions.width - 78
                    font.pixelSize: win.unit * 1.15
                    font.weight: Font.DemiBold
                    textFormat: Text.PlainText
                    readonly property bool article: lane.view.threadNote.kind === 30023 && !!lane.view.threadNote.title
                    text: article ? lane.view.threadNote.title : lane.view.profile.name || ""
                    elide: Text.ElideRight
                    visible: article || (lane.profilePage && list.headerItem &&
                        list.headerItem.y + list.profileHeader.identityBottom <= list.contentY + bar.height * bar.fraction)
                    TapHandler { enabled: parent.article; onTapped: win.jump(0) }
                }
                Row {
                    id: toolbarActions
                    visible: !lane.tracker
                    anchors.right: parent.right
                    anchors.rightMargin: bar.floating && lane.gutters ? -58 : 8
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.verticalCenterOffset: bar.controlOffset
                    spacing: 6
                    IconButton {
                        visible: !!lane.hashtag
                        selected: lane.tagFollowed
                        glyph: selected ? "check" : "plus"
                        hint: selected ? qsTr("Unfollow hashtag") : qsTr("Follow hashtag")
                        onClicked: {
                            win.activateColumn(lane.slot)
                            account.editList(10015, "t", lane.hashtag, !lane.tagFollowed, "#" + lane.hashtag)
                        }
                    }
                    IconButton {
                        visible: !!lane.publicPointer
                        glyph: "share"
                        hint: win.shareTitle + " (Ctrl+Shift+S)"
                        onClicked: appPicker.share()
                        DragHandler {
                            id: shareDrag
                            target: null
                            acceptedButtons: Qt.LeftButton
                        }
                        Drag.active: shareDrag.active
                        Drag.dragType: Drag.Automatic
                        Drag.supportedActions: Qt.CopyAction
                        Drag.mimeData: ({"text/plain": win.shareLink, "text/uri-list": win.shareLink})
                    }
                    IconButton {
                        id: moreReference
                        visible: !!lane.publicPointer
                        glyph: "overflow"
                        hint: qsTr("More reference actions (Alt+M)")
                        onClicked: win.referenceActions()
                    }
                    IconButton { glyph: "help"; hint: qsTr("Command palette"); visible: !bar.floating && lane.width > 488; onClicked: help.showCommands() }
                    IconButton {
                        visible: lane.profilePage
                        glyph: "settings"
                        hint: qsTr("Settings")
                        onClicked: settingsSheet.open()
                    }
                    IconButton {
                        visible: !!lane.detailSource && !!lane.history.length
                        glyph: "close"
                        hint: qsTr("Close")
                        onClicked: {
                            win.activateColumn(lane.slot)
                            win.closeDetail()
                        }
                    }
                    AbstractButton {
                        id: accountButton
                        visible: !lane.profilePage && (lane.selected || !bar.floating) && !(lane.detailSource && lane.history.length)
                        width: 48
                        height: 48
                        padding: 0
                        focusPolicy: Qt.NoFocus
                        anchors.verticalCenter: parent.verticalCenter
                        Accessible.name: qsTr("My profile")
                        Accessible.description: account.wallet ? qsTr("Wallet connected") : qsTr("Wallet not connected")
                        ToolTip.text: bar.floating ? qsTr("My profile · Right-click for notifications (3)") : Accessible.name
                        ToolTip.visible: hovered
                        ToolTip.delay: 500
                        onClicked: win.go("profile", account.pubkey)
                        RightClick { enabled: bar.floating; onTriggered: win.selectFeed("notifications") }
                        background: null
                        contentItem: Item {
                            Rectangle {
                                visible: bar.floating
                                anchors.centerIn: parent
                                width: 40
                                height: width
                                radius: width / 2
                                color: win.color
                                border.width: 2
                                border.color: account.wallet ? "#ffb300" : theme.light ? "#c1cbd2" : "#40494f"
                            }
                            Avatar {
                                width: bar.floating ? 36 : 48
                                anchors.centerIn: parent
                                person: lane.view.profile.self || ({})
                                Rectangle {
                                    width: 10; height: 10; radius: 5; z: 2
                                    anchors.right: parent.right
                                    anchors.bottom: parent.bottom
                                    visible: !!lane.view.profile.locked?.length
                                    color: win.blue
                                    border.color: win.color
                                }
                            }
                        }
                    }
                }
            }

            TapHandler {
                enabled: feedHint.visible
                onTapped: preferences.feedHintSeen = true
            }
            FirstUseHint {
                id: feedHint
                z: 6
                anchors.horizontalCenter: parent.horizontalCenter
                y: categories.y + 8 - height
                readonly property bool eligible: !lane.multiple && lane.selected && !preferences.feedHintSeen && win.reading && bar.floating && bar.fraction === 1
                visible: eligible && !hintDelay.running
                Timer { id: hintDelay; interval: 700; running: feedHint.eligible }
                text: qsTr("Switch feeds with [ and ].")
                Timer { interval: 5000; running: feedHint.visible; onTriggered: preferences.feedHintSeen = true }
                surface: win.panel
                ink: win.ink
                pointsUp: false
                centered: true
                onClicked: preferences.feedHintSeen = true
            }
            Rectangle {
                id: categories
                width: parent.width
                height: bar.floating ? (lane.multiple ? 0 : 64) : 56
                z: 4
                visible: lane.view.mode !== "thread" && !lane.tracker
                property real lift: 0
                function resetReveal() {
                    grace.stop()
                    lower.stop()
                    lift = 0
                }
                function reveal() {
                    if (!bar.floating) return
                    lower.stop()
                    lift = 1
                    grace.restart()
                }
                Timer {
                    id: grace
                    interval: 2200
                    onTriggered: lower.restart()
                }
                NumberAnimation {
                    id: lower
                    target: categories
                    property: "lift"
                    to: 0
                    duration: win.animate ? 240 : 0
                    easing.type: Easing.InOutCubic
                }
                color: lane.profilePage ? win.color : "transparent"
                readonly property real natural: list.headerItem
                    ? list.headerItem.y + list.headerItem.height - height - list.contentY : 0
                y: lane.profilePage ? Math.max(list.cover - height, natural)
                    : bar.floating ? lane.height - Math.max(bar.fraction, lift) * height : bar.y + bar.height - height
                IconButton {
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.left: parent.left
                    anchors.leftMargin: lane.gutters ? -54 : 8
                    visible: !lane.multiple && lane.selected && bar.floating && (lane.gutters || !lane.history.length)
                    glyph: "help"; hint: qsTr("Command palette")
                    onClicked: help.showCommands()
                }
                IconButton {
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.left: parent.left
                    anchors.leftMargin: 8
                    visible: !lane.multiple && bar.floating && !lane.gutters && !!lane.history.length
                    glyph: "back"; hint: qsTr("Back"); tint: win.blue
                    background: Rectangle { radius: height / 2; color: win.panel }
                    onClicked: win.back()
                }
                FeedSelector {
                    id: selector
                    visible: !lane.multiple || !bar.floating
                    anchors.centerIn: parent
                    color: bar.floating ? Qt.alpha(win.panel, 0.82) : win.color
                    tint: win.blue
                    secondary: bar.floating ? win.blue : win.muted
                    page: lane.lookup ? "search" : lane.view.mode
                    mainFeed: bar.floating
                    animate: win.animate
                    swiping: feedSwipe.active || touchSwipe.active
                    swipeOffset: touchSwipe.offset
                    topic: !!lane.hashtag
                    profile: lane.profilePage
                    discovered: bar.floating ? win.discoveredFeeds : lane.view.profile.categories || []
                    onProgressChanged: if (progress !== index) categories.reveal()
                    onNavigate: page => {
                        win.activateColumn(lane.slot)
                        win.selectFeed(page)
                    }
                    onReturnToPosts: win.returnToPosts()
                }
            }

            // Let the list keep vertical flicks, the mouse keep text
            // selection and a photo carousel keep even its edge swipes.
            Item {
                anchors.fill: parent
                z: 1.5
                containmentMask: QtObject {
                    function contains(point: point): bool {
                        return feedSwipe.accepts(point.x, point.y)
                    }
                }
                DragHandler {
                    id: touchSwipe
                    target: null
                    acceptedDevices: PointerDevice.TouchScreen
                    enabled: lane.selected && (lane.multiple ? win.clearReader : win.browsingTabs)
                    yAxis.enabled: false
                    dragThreshold: 16
                    readonly property real offset: !active ? 0
                        : Math.max(-1, Math.min(1, (win.rtl ? 1 : -1) * activeTranslation.x / lane.width))
                    onGrabChanged: (transition, event) => {
                        if (transition !== PointerDevice.UngrabExclusive || event.state !== EventPoint.Released) return
                        const dx = event.scenePosition.x - event.scenePressPosition.x
                        const dy = event.scenePosition.y - event.scenePressPosition.y
                        if (Math.abs(dx) >= Math.min(96, lane.width / 6) && Math.abs(dx) > 2 * Math.abs(dy))
                            if (lane.multiple) win.scrollDeck(win.firstColumn + (dx < 0 ? 1 : -1) * (win.rtl ? -1 : 1))
                            else selector.move((dx < 0 ? 1 : -1) * (win.rtl ? -1 : 1))
                    }
                }
            }

            // In a narrow window a touchpad stroke moves the switcher.
            WheelHandler {
                id: feedSwipe
                enabled: !lane.multiple && lane.selected && win.browsingTabs
                orientation: Qt.Horizontal
                target: null
                property real distance: 0
                property bool switched: false
                onActiveChanged: if (!active) {
                    distance = 0
                    switched = false
                }
                function overCarousel(row, x, y) { return row?.post?.overCarousel(x, y) }
                function accepts(x, y) {
                    if (!lane.multiple && (y < list.cover || (bar.floating && y >= categories.y))) return false
                    if (lane.lookup) return y > 72
                    const row = list.itemAt(x, y + list.contentY)
                    return !overCarousel(row, x, y)
                }
                onWheel: event => {
                    const d = event.pixelDelta.x ? event.pixelDelta : event.angleDelta
                    if (Math.abs(d.x) < 2 * Math.abs(d.y) || !d.x || !accepts(event.x, event.y)) {
                        event.accepted = false
                        return
                    }
                    if (switched) return
                    distance += d.x
                    if (Math.abs(distance) < 80) return
                    switched = true
                    categories.reveal()
                    selector.move((distance > 0 ? 1 : -1) * (win.rtl ? -1 : 1))
                }
            }

            // The ListView moves focus to its current delegate when results
            // change. Scroll the editor with the header outside that focus scope.
            Item {
                id: notificationSearch
                visible: alerts.visible
                anchors.fill: list
                clip: true
                z: 1
                Item {
                    id: searchSlot
                    width: parent.width
                    height: alerts.searchHeight
                    y: (list.headerItem?.y ?? 0) - list.contentY
                }
            }
            NotificationFilters {
                id: alerts
                visible: lane.view.mode === "notifications" && backend.loggedIn
                width: parent.width
                y: 0
                accountSpace: lane.gutters ? 0 : 60
                z: 2
                Rectangle { anchors.fill: parent; color: win.color; z: -1 }
                mask: visible ? Number(lane.view.target) || 0 : 0
                searchHost: searchSlot
                onChange: mask => {
                    if (mask === alerts.mask) return
                    lane.restore = {top: true}
                    sync.edit({filters: mask})
                }
                onVisibleChanged: if (visible) sync.refresh(!!sync.warning)
                onSearch: query => { if (lane.selected) backend.searchNotifications(query) }
            }
            ListView {
                id: list
                Connections {
                    target: list
                    function onContentYChanged() { Qt.callLater(playback.plan) }
                    function onHeightChanged() { Qt.callLater(playback.plan) }
                    function onWidthChanged() { Qt.callLater(playback.plan) }
                    function onVisibleChanged() { Qt.callLater(playback.plan) }
                    function onContentHeightChanged() { Qt.callLater(playback.plan) }
                    function onCoverChanged() { Qt.callLater(playback.plan) }
                }
                // Keep outside clicks from opening a note, profile or photo.
                // This child of the scrolling content lets ListView steal drags.
                MouseArea {
                    parent: list.contentItem
                    z: 100
                    y: list.contentY
                    width: list.width
                    height: list.height
                    visible: lane.selected && !!win.revealedPerson
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    onPressed: mouse => {
                        const controls = win.personControls
                        if (controls && controls.contains(mapToItem(controls, mouse.x, mouse.y)))
                            mouse.accepted = false
                    }
                    onClicked: win.actionsFor = ""
                }
                // The rail runs through the center of the 36 px author picture.
                readonly property int postMargin: 16
                readonly property int railX: postMargin + 18
                readonly property int actionHeight: 40
                visible: !lane.lookup
                anchors.bottomMargin: lane.gutters || lane.multiple ? 0 : 68
                objectName: "feed"
                anchors.fill: parent
                // Keep the viewport fixed. The scrollable inset lets a reader
                // bar and the first row travel together, without charging the
                // scroll distance twice or interrupting a flick on resize.
                // Leave room for the column icon above the first row.
                readonly property bool inset: bar.heading || bar.floating && !lane.gutters && !alerts.visible
                    && ["photos", "apps", "zaps", "hashtags", "people"].includes(lane.view.mode)
                topMargin: alerts.visible ? alerts.height : !bar.floating || inset ? bar.height : 0
                readonly property real startY: (headerItem?.y ?? originY) - topMargin
                readonly property real travel: bar.height + (lane.profilePage ? categories.height : 0)
                readonly property real fullCover: bar.floating ? (alerts.visible ? alerts.height : 0) : travel
                readonly property real cover: bar.floating && !bar.heading ? fullCover : travel * bar.fraction
                clip: true
                model: lane.view
                // The photo shortcuts already move by one tile or row.
                keyNavigationEnabled: lane.view.mode !== "photos"
                function containPhoto() {
                    if (!lane.selected || !lane.keyboard || lane.view.mode !== "photos" || currentIndex < 0) return
                    forceLayout()
                    positionViewAtIndex(currentIndex, ListView.Contain)
                    if (!currentItem) return
                    const top = currentItem.y - cover
                    const bottom = currentItem.y + currentItem.height - height + bottomMargin
                    contentY = Math.max(startY, Math.min(top, Math.max(bottom, contentY)))
                }
                // Keep nearby delegates warm without drawing outside the viewport.
                cacheBuffer: lane.wideGrid ? 128 : 320
                // Keep the gesture on the outer list. A short or empty page
                // still needs vertical drags even when there is no scroll range.
                flickableDirection: Flickable.VerticalFlick
                readonly property bool remote: !lane.lookup && lane.view.mode !== "saved" && lane.view.mode !== "search"
                property bool requesting: false
                readonly property bool refreshing: remote && (requesting || !!lane.view.profile.refreshing)
                readonly property bool canPull: remote && !refreshing && !lane.view.profile.restoring
                readonly property real pull: canPull && dragging ? Math.max(0, -verticalOvershoot) : 0
                property bool releaseToRefresh: false
                Accessible.role: Accessible.List
                Accessible.description: remote ? qsTr("Refresh (Ctrl+R)") : ""
                Accessible.onPressAction: if (canPull && win.reading) win.refreshFeed()
                Accessible.onToggleAction: bar.fraction = 1
                onCanPullChanged: if (!canPull) releaseToRefresh = false
                boundsBehavior: canPull ? Flickable.DragOverBounds : Flickable.StopAtBounds
                boundsMovement: Flickable.StopAtBounds
                onVerticalOvershootChanged: if (canPull && dragging) {
                    if (verticalOvershoot < 0) bar.fraction = 1
                    releaseToRefresh = verticalOvershoot <= -64
                }
                onDragEnded: {
                    if (lane.selected && canPull && releaseToRefresh) win.refreshFeed()
                    releaseToRefresh = false
                }
                ScrollBar.vertical: ScrollBar {}
                // Each visible column keeps its own lookup window. A model
                // reset can briefly select row zero before the anchor returns.
                function reportFocus() {
                    if (!visible || lane.restore || !count) return
                    const top = alerts.visible || lane.wideGrid ? indexAt(10, contentY + cover + 1) : -1
                    const span = lane.view.gridColumns
                    const capacity = lane.wideGrid ? span * (1 + Math.ceil(height / Math.max(1, Math.floor((width - 4) / span)))) : 0
                    backend.focusIndex(lane.slot, top >= 0 ? top : currentIndex, capacity)
                }
                onCurrentIndexChanged: if (!lane.restore) Qt.callLater(reportFocus)
                onVisibleChanged: if (visible) Qt.callLater(reportFocus)
                // Keep a newly opened profile at its banner while image sizes settle.
                property bool pinHeader: true
                function showBeginning() {
                    positionViewAtBeginning()
                    // Qt may position the first row or header flush with the viewport.
                    // Restore the extra space occupied by the floating toolbar.
                    contentY = startY
                }
                function showProfileTabs() {
                    contentY = (headerItem?.y ?? originY) + (headerItem?.height ?? 0) - cover
                }
                function alignHeader() {
                    if (moving) return
                    if (lane.profilePage && lane.restore?.top === false && !count) showProfileTabs()
                    else if (pinHeader && Math.abs(contentY - startY) > 0.5) showBeginning()
                }
                // Short conversations need just enough room below the final
                // reply for the entry note to sit at the top of the viewport.
                property string entryId: ""
                property int entryIndex: -1
                property real entryOffset: 0
                property real tailSpace: 0
                property string previousSummary: ""
                // Short profile tabs need a full viewport below the bio,
                // including while the first relay results are pending.
                bottomMargin: lane.profilePage ? Math.max(0, height - contentHeight + (headerItem?.height ?? 0))
                    : bar.floating ? (lane.gutters || lane.multiple ? 76 : 8) : tailSpace
                function setEntry(index, offset) {
                    entryIndex = index
                    entryId = index >= 0 ? lane.view.get(index).id : ""
                    entryOffset = offset
                    tailSpace = entryId ? height + entryOffset : 0
                }
                function alignRow(index, offset) {
                    if (!itemAtIndex(index)) {
                        positionViewAtIndex(index, ListView.Beginning)
                        forceLayout()
                    }
                    const cell = itemAtIndex(index)
                    fitThread()
                    if (cell) contentY = cell.y + (entryId ? Math.min(offset, Math.max(0, cell.height - cover - 1)) : offset)
                    returnToBounds()
                }
                function fitThread() {
                    if (entryIndex < 0 || !count) return
                    const start = itemAtIndex(entryIndex)
                    const end = itemAtIndex(count - 1)
                    if (start) {
                        // A folded post may now be shorter than its saved offset.
                        const offset = Math.min(entryOffset, Math.max(0, start.height - 1))
                        tailSpace = end ? Math.max(0, height + offset - (end.y + end.height - start.y)) : 0
                    }
                    else if (end) tailSpace = 0
                }
                onContentHeightChanged: {
                    Qt.callLater(alignHeader)
                    Qt.callLater(fitThread)
                }
                onHeightChanged: {
                    Qt.callLater(fitThread)
                    if (lane.wideGrid) Qt.callLater(reportFocus)
                }
                readonly property var profileHeader: headerItem
                property real previousY: 0
                onMovementStarted: {
                    win.activateColumn(lane.slot)
                    if (feedHint.visible) preferences.feedHintSeen = true
                    pinHeader = false
                    win.actionsFor = ""
                    if (alerts.editing) alerts.finishSearch()
                    lane.keyboard = false
                    previousY = contentY
                }
                function loadMoreIfNeeded() {
                    if (!lane.selected || gallery.visible || !count || requesting || releaseToRefresh || lane.view.profile.loadingHistory) return
                    if (atYEnd || indexAt(10, contentY + height - 1) >= count - 6) backend.more()
                }
                function followScroll(delta) {
                    if (lane.restore || !travel) return
                    bar.fraction = atYBeginning ? 1 : Math.max(0, Math.min(1, bar.fraction - delta / travel))
                }
                onContentYChanged: {
                    const delta = contentY - previousY
                    previousY = contentY
                    if ((alerts.visible || lane.wideGrid) && !lane.restore) Qt.callLater(reportFocus)
                    if (!moving || lane.restore) return
                    followScroll(delta)
                    loadMoreIfNeeded()
                }
                onMovementEnded: {
                    const i = indexAt(10, contentY + cover + 40)
                    if (i >= 0) currentIndex = i
                    loadMoreIfNeeded()
                }
                header: Item {
                    width: list.width
                    visible: alerts.visible || lane.profilePage || lane.view.mode === "search"
                    height: alerts.visible ? alerts.searchHeight : heading.height
                    readonly property real identityBottom: heading.identityBottom
                    readonly property var quoteSelection: heading.quoteSelection
                    onHeightChanged: Qt.callLater(list.alignHeader)
                    ProfileHeading { id: heading }
                }
                component ProfileHeading: Column {
                    id: profileHeading
                    property var quoteRow: null
                    property var quoteEditor: null
                    readonly property var quoteSelection: quoteEditor?.activeFocus && quoteEditor.visible
                        && quoteEditor.plainSelection && quoteRow?.id === quoteEditor.ownerId
                        ? {row: quoteRow, editor: quoteEditor} : null
                    readonly property real identityBottom: identityRow.y + identityRow.height
                    width: list.width - 44
                    x: 22
                    visible: lane.profilePage || lane.view.mode === "search"
                    height: visible ? implicitHeight : 0
                    spacing: lane.profilePage ? 16 : 10
                    topPadding: lane.profilePage && !banner.visible ? 24 : 0
                    readonly property var pictures: lane.profilePage
                        ? [lane.view.profile.avatar, lane.view.profile.banner].filter(Boolean) : []
                    function openPictures(at = 0) {
                        if (!pictures.length || !win.readerAvailable) return
                        win.activateColumn(lane.slot)
                        win.actionsFor = ""
                        win.showAlbum({photos: pictures}, at)
                    }
                    CommandKey {
                        sequence: "Ctrl+M"
                        autoRepeat: false
                        enabled: lane.selected && win.reading && profileHeading.pictures.length > 0
                        onActivated: profileHeading.openPictures()
                    }
                    Item {
                        id: banner
                        x: -profileHeading.x
                        width: list.width
                        // The avatar straddles the bottom edge of the banner.
                        height: coverImage.height - 28 - profileHeading.spacing
                        visible: lane.profilePage && !!lane.view.profile.banner
                        RemoteImage {
                            id: coverImage
                            width: parent.width
                            height: 176
                            requestUrl: banner.visible ? backend.imageSource(lane.view.profile.banner) : ""
                            sourceSize: Qt.size(1440, 720)
                            fillMode: Image.PreserveAspectCrop
                            clip: true
                            Accessible.role: Accessible.Button
                            Accessible.name: qsTr("Open profile banner")
                            Accessible.onPressAction: profileHeading.openPictures(profileHeading.pictures.length - 1)
                            // The row overlaps the fade. A passive tap handler
                            // there would also open the banner on avatar clicks.
                            Item {
                                width: parent.width
                                height: banner.height + profileHeading.spacing
                                TapHandler { onTapped: profileHeading.openPictures(profileHeading.pictures.length - 1) }
                            }
                            Rectangle {
                                anchors.bottom: parent.bottom
                                width: parent.width
                                height: 56
                                gradient: Gradient {
                                    GradientStop { position: 0; color: Qt.alpha(win.color, 0) }
                                    GradientStop { position: 1; color: win.color }
                                }
                            }
                        }
                    }
                    RowLayout {
                        id: identityRow
                        width: parent.width
                        spacing: 14
                        Avatar {
                            visible: lane.profilePage
                            person: lane.view.profile
                            Layout.preferredWidth: 56
                            Layout.preferredHeight: 56
                            Accessible.role: profileHeading.pictures.length ? Accessible.Button : Accessible.Graphic
                            Accessible.name: qsTr("Profile picture")
                            Accessible.onPressAction: profileHeading.openPictures()
                            PersonTap {
                                token: lane.profileToken
                                person: lane.view.profile
                                onOpen: profileHeading.openPictures()
                            }
                        }
                        PersonStrip {
                            viewport: list
                            profile: true
                            person: lane.view.profile
                            token: lane.profileToken
                        }
                        ColumnLayout {
                            id: names
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            spacing: 2
                            Text {
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                font.pixelSize: win.unit * 1.3
                                font.weight: Font.DemiBold
                                color: win.ink
                                wrapMode: Text.Wrap
                                maximumLineCount: 2
                                elide: Text.ElideRight
                                textFormat: Text.PlainText
                                text: lane.profilePage ? lane.view.profile.name || "" : lane.view.target
                                PersonTap {
                                    enabled: lane.profilePage
                                    token: lane.profileToken
                                    person: lane.view.profile
                                    onOpen: win.togglePerson(lane.profileToken, lane.view.profile)
                                }
                            }
                            IdentityBadge {
                                id: identity
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                details: verification
                                claim: lane.profilePage ? lane.view.profile.nip05 || "" : ""
                                author: lane.view.profile.author === lane.view.target ? lane.view.target : ""
                                readonly property real claimY: (list.headerItem?.y || 0) + identityRow.y + names.y + y - list.contentY
                                exposed: win.reading && claimY < list.height && claimY + height > bar.y + bar.height
                                    && (claimY < categories.y || claimY + height > categories.y + categories.height)
                                CommandKey {
                                    sequence: "Shift+I"
                                    enabled: lane.selected && identity.visible && identity.exposed
                                    onActivated: identity.click()
                                }
                            }
                            Text {
                                visible: lane.profilePage && !identity.claim && !!lane.view.profile.handle
                                    && lane.view.profile.handle !== lane.view.profile.name
                                Layout.fillWidth: true
                                elide: Text.ElideRight
                                text: "@" + (lane.view.profile.handle || "")
                                textFormat: Text.PlainText
                                color: win.muted
                            }
                        }
                        Row {
                            visible: lane.profilePage && (!lane.selected || win.actionsFor !== lane.profileToken)
                            ProfileAction {
                                visible: win.isMuted(lane.view.target)
                                hint: qsTr("Muted account")
                                glyph: "muted-person"
                                tint: win.moderation
                                onClicked: win.togglePerson(lane.profileToken, lane.view.profile)
                            }
                            ProfileAction {
                                visible: lane.view.target !== account.pubkey
                                readonly property bool active: win.following(lane.view.target)
                                hint: active ? qsTr("Unfollow") : qsTr("Follow")
                                enabled: !listEdits.pendingFollows.includes(lane.view.target)
                                glyph: !enabled ? "hourglass" : active ? "person-check" : "plus"
                                onClicked: {
                                    win.activateColumn(lane.slot)
                                    win.editPerson(lane.view.profile, false)
                                }
                            }
                            ProfileAction {
                                visible: lane.view.target === account.pubkey
                                glyph: "people"
                                hint: qsTr("Manage lists")
                                onClicked: lists.show("following")
                            }
                            ProfileAction {
                                id: website
                                visible: !!lane.view.profile.website
                                glyph: "website"
                                hint: qsTr("Open profile homepage") + " (Shift+W)"
                                onClicked: win.openTextLink(lane.view.profile.website)
                                CommandKey {
                                    sequence: "Shift+W"
                                    enabled: lane.selected && win.reading && website.visible
                                    onActivated: website.click()
                                }
                            }
                            ProfileAction {
                                id: lightning
                                visible: !!lane.view.profile.lightning
                                glyph: "bolt"
                                hint: qsTr("Copy Lightning address") + " (Ctrl+Alt+Z)"
                                onClicked: {
                                    backend.copySelection(lane.view.profile.lightning)
                                    win.notify(qsTr("Lightning address copied"))
                                }
                                CommandKey {
                                    sequence: "Ctrl+Alt+Z"
                                    enabled: lane.selected && win.reading && lightning.visible
                                    onActivated: lightning.click()
                                }
                            }
                        }
                    }
                    Column {
                        id: biography
                        width: parent.width
                        spacing: 12
                        visible: lane.profilePage && !!lane.view.profile.about
                        readonly property string owner: "bio:" + lane.view.target
                        readonly property bool expanded: lane.unfolded.includes(owner)
                        readonly property var cards: lane.view.profile.bioQuotes || []
                        readonly property var sections: !visible ? [] : expanded && lane.view.profile.bioParts
                            ? lane.view.profile.bioParts : [{text: lane.view.profile.about}]
                        Repeater {
                            model: biography.sections.length
                            delegate: Loader {
                                id: section
                                required property int index
                                readonly property var part: biography.sections[index] || ({})
                                width: biography.width
                                sourceComponent: part.quote === undefined ? bioText : bioCard
                                Component {
                                    id: bioText
                                    LinkBody {
                                        unit: win.unit
                                        id: profileText
                                        biography: true
                                        CommandKey {
                                            sequence: "Shift+X"
                                            enabled: lane.selected && win.reading && lane.profilePage && section.compact
                                            onActivated: profileText.toggleText()
                                        }
                                        hasCards: section.hasQuotes
                                        onToggleRequested: lane.toggleProse(section.bioKey)
                                        previewLines: section.compact ? 3 : 0
                                        previews: false
                                        controller: playback
                                        selected: false
                                        noteId: section.bioKey
                                        parts: [section.part]
                                        mentions: lane.view.profile.bioMentions || ({})
                                        onNavigate: link => win.openTextLink(link)
                                        onCopied: win.notify(qsTr("Copied"))
                                        onContextRequested: (editor, link) => passageMenu.show(null, editor, link, false, false)
                                    }
                                }
                                readonly property bool hasQuotes: biography.cards.length > 0
                                readonly property bool compact: !biography.expanded
                                readonly property string bioKey: biography.owner
                                Component {
                                    id: bioCard
                                    ReaderQuote {
                                        columnPane: lane
                                        viewport: list
                                        ownerToken: section.bioKey
                                        entry: biography.cards[section.part.quote] || ({})
                                        delegateItem: list.headerItem
                                        selected: false
                                        onTextSelected: (row, editor) => {
                                            profileHeading.quoteRow = row
                                            profileHeading.quoteEditor = editor
                                        }
                                        onContextRequested: (row, editor, link) => passageMenu.show(row, editor, link,
                                            false, translation.eligible(row, editor.plainSelection))
                                    }
                                }
                            }
                        }
                        Compact {
                            anchors.horizontalCenter: parent.horizontalCenter
                            visible: biography.expanded
                            glyph: "expand"
                            rotation: 180
                            hint: qsTr("Collapse biography")
                            onClicked: lane.toggleProse(biography.owner)
                        }
                        CommandKey {
                            sequence: "Shift+X"
                            enabled: lane.selected && win.reading && biography.visible && biography.expanded
                            onActivated: lane.toggleProse(biography.owner)
                        }
                    }
                    Item { width: 1; height: lane.profilePage ? categories.height : 18 }
                }
                delegate: Loader {
                    id: threadDelegate
                    required property int index
                    required property var note
                    readonly property bool focusNote: lane.view.mode === "thread" && lane.view.profile.threadId === note.id
                    readonly property var post: item as PostRow
                    readonly property string selection: post?.selection || ""
                    readonly property var directory: post?.directory || null
                    readonly property int photoIndex: post?.photoIndex || 0
                    width: list.width
                    sourceComponent: note.grid ? gridDelegate : note.tag ? topicDelegate
                        : note.person ? personDelegate : note.gap === "repost" || note.gap === "bookmarks" ? referenceDelegate
                        : note.gap && list.count === 1 && lane.view.mode === "thread" && ["missing", "hidden"].includes(note.gap)
                            ? unavailableDelegate : note.gap ? gapDelegate : note.project && !note.notification && lane.expandedId !== note.id
                            && (!lane.selected || win.actionsFor !== note.id) ? projectDelegate : postDelegate
                    Component {
                        id: projectDelegate
                        Column {
                            topPadding: attribution.visible ? 16 : 0
                            Attribution {
                                id: attribution
                                x: 24
                                width: parent.width - 48
                                people: threadDelegate.note.reposters || []
                            }
                            ProjectCard {
                                width: parent.width
                                project: threadDelegate.note.project || ({})
                                unit: win.unit
                                onOpen: {
                                    list.currentIndex = threadDelegate.index
                                    win.openNote(threadDelegate.note)
                                }
                            }
                        }
                    }
                    Component {
                        id: gridDelegate
                        PhotoRow {
                            viewport: list
                            delegateItem: threadDelegate
                            columns: lane.view.gridColumns
                            tiles: threadDelegate.note.grid || []
                            accent: win.blue
                            wash: win.wash
                            foreground: win.reading
                            highlighted: lane.selected && lane.keyboard && threadDelegate.ListView.isCurrentItem
                                ? Math.min(lane.gridColumn, tiles.length - 1) : -1
                            onOpen: column => {
                                list.currentIndex = threadDelegate.index
                                lane.gridColumn = column
                                gallery.showGrid(tiles[column].key)
                            }
                        }
                    }
                    Component {
                        id: topicDelegate
                        ItemDelegate {
                            implicitHeight: 56
                            leftPadding: 24
                            rightPadding: 24
                            focusPolicy: Qt.NoFocus
                            Accessible.name: "#" + threadDelegate.note.tag
                            contentItem: Text {
                                text: "#" + threadDelegate.note.tag
                                textFormat: Text.PlainText
                                font.pixelSize: win.unit * 1.05
                                font.weight: Font.Medium
                                elide: Text.ElideRight
                                verticalAlignment: Text.AlignVCenter
                                color: win.blue
                            }
                            onClicked: {
                                list.currentIndex = threadDelegate.index
                                win.openNote(threadDelegate.note)
                            }
                        }
                    }
                    Component {
                        id: personDelegate
                        Column {
                            function activate() { win.go("profile", threadDelegate.note.person) }
                            Text {
                                x: 24
                                width: parent.width - 48
                                visible: !!text
                                topPadding: 12
                                text: threadDelegate.note.title || ""
                                textFormat: Text.PlainText
                                color: win.ink
                                font.weight: Font.DemiBold
                                wrapMode: Text.Wrap
                            }
                            ProfileListRow {
                                width: parent.width
                                person: threadDelegate.note.directory || ({})
                                identityDetails: verification
                                current: lane.selected && threadDelegate.ListView.isCurrentItem
                                readonly property real rowTop: threadDelegate.y + y - list.contentY
                                exposed: win.reading && rowTop < list.height && rowTop + height > list.cover
                                onClicked: {
                                    list.currentIndex = threadDelegate.index
                                    win.go("profile", author)
                                }
                            }
                        }
                    }
                    Component {
                        id: referenceDelegate
                        Column {
                            readonly property bool bookmark: threadDelegate.note.gap === "bookmarks"
                            topPadding: bookmark ? 24 : 16
                            bottomPadding: topPadding
                            spacing: bookmark ? 12 : 8
                            function activate() { referenceCard.activated() }
                            Text {
                                x: 24
                                width: parent.width - 48
                                visible: !!text
                                text: threadDelegate.note.title || ""
                                textFormat: Text.PlainText
                                color: win.ink
                                font.weight: Font.DemiBold
                                font.pixelSize: 13
                                wrapMode: Text.Wrap
                            }
                            Attribution {
                                x: 22
                                width: parent.width - 44
                                people: threadDelegate.note.reposters || []
                            }
                            ReaderQuote {
                                columnPane: lane
                                viewport: list
                                x: 24
                                width: parent.width - 48
                                delegateItem: threadDelegate
                                ownerToken: threadDelegate.note.id
                                id: referenceCard
                                bookmark: threadDelegate.note.gap === "bookmarks"
                                entry: threadDelegate.note.reference || threadDelegate.note.quotes?.[0] || ({})
                                selected: lane.selected && threadDelegate.ListView.isCurrentItem
                                Accessible.description: entry.browser ? qsTr("Open in browser")
                                    : threadDelegate.note.loading ? qsTr("Loading original…") : qsTr("Open original")
                            }
                        }
                    }
                    Component {
                        id: unavailableDelegate
                        Item {
                            implicitHeight: 112
                            function activate() { readerStatus.show(lane.details) }
                            BusyIndicator {
                                anchors.centerIn: parent
                                width: 28
                                height: width
                                running: !!threadDelegate.note.loading
                                visible: running
                            }
                            ReaderIndicator {
                                details: lane.details
                                visible: !threadDelegate.note.loading
                                anchors.centerIn: parent
                            }
                        }
                    }
                    Component { id: gapDelegate; GapRow { host: threadDelegate } }
                    Component { id: postDelegate; PostRow { host: threadDelegate } }
                    function expand() {
                        if (note.loading) return
                        list.currentIndex = index
                        if (note.ancestorLimit) return readerStatus.showLimit(note.ancestorLimit)
                        if (lane.view.mode === "thread") backend.expandThread(note.id)
                        else if (!note.gap) win.openNote(note)
                    }
                    Rectangle {
                        // Match the square selection frame in the photo grid.
                        anchors.fill: parent
                        color: "transparent"
                        border.width: 3
                        border.color: win.blue
                        z: 2
                        visible: !threadDelegate.note.grid && threadDelegate.ListView.isCurrentItem && lane.selected && lane.keyboard
                    }
                    Rectangle {
                        visible: !!threadDelegate.note.railAbove
                        x: list.railX - width / 2
                        width: 2
                        height: threadDelegate.note.gap ? 6 : threadDelegate.post?.avatarTop ?? 18
                        color: win.rail
                    }
                }
                component GapRow: Item {
                    id: gap
                    required property var host
                    readonly property var note: host.note
                    readonly property bool earlier: ["earlier", "missing"].includes(note.gap)
                    readonly property bool spam: note.gap === "spam"
                    readonly property bool mutedGap: note.gap === "muted" || spam
                    readonly property bool wordMatch: mutedGap && !!note.wordMatch
                    readonly property string identity: (wordMatch ? "word" : note.gap) + "/" + note.id
                    readonly property real expiry: (note.expires || 0) * 1000
                    property bool expired: false
                    readonly property bool cached: !expired && (mutedGap ? !!note.mutedText : note.gap === "deleted" && !!note.deletedText)
                    onIdentityChanged: revealed = false
                    onExpiryChanged: checkExpiry()
                    function checkExpiry() {
                        expiryTimer.stop()
                        const left = expiry - Date.now()
                        expired = expiry > 0 && left <= 0
                        if (left > 0) {
                            expiryTimer.interval = Math.min(60000, left)
                            expiryTimer.start()
                        }
                    }
                    Timer { id: expiryTimer; onTriggered: gap.checkExpiry() }
                    Rectangle {
                        anchors.fill: parent
                        color: win.moderation
                        opacity: gap.note.mutedSection ? 0.045 : 0
                    }
                    Text {
                        id: mutedHeading
                        x: 24
                        width: parent.width - 2 * x
                        visible: !!gap.note.mutedStart || !!gap.note.spamStart
                        height: visible ? implicitHeight : 0
                        topPadding: 20
                        bottomPadding: 4
                        text: gap.spam ? qsTr("Suspected spam") : qsTr("Muted replies")
                        color: win.muted
                        font.pixelSize: win.unit * 0.84
                        elide: Text.ElideRight
                    }
                    property bool revealed: false
                    onCachedChanged: if (!cached) revealed = false
                    implicitHeight: preview.y + preview.height
                    function activate() {
                        list.currentIndex = host.index
                        checkExpiry()
                        if (cached) revealed = !revealed
                        else explain()
                    }
                    function explain() {
                        if (earlier) host.expand()
                        else if (note.gap === "unsupported" && note.externalUrl) Qt.openUrlExternally(note.externalUrl)
                        else win.notify(reason.hint)
                    }
                    Rectangle {
                        visible: !!gap.note.railBelow
                        x: list.railX - width / 2; y: mutedHeading.height + 50
                        width: 2
                        height: parent.height - y
                        color: win.rail
                    }
                    IconButton {
                        id: reason
                        x: list.railX - width / 2; y: mutedHeading.height + 6
                        glyph: gap.earlier ? "thread-more" : gap.note.gap === "deleted" ? "trash"
                            : gap.spam ? "spam" : gap.wordMatch ? "muted-word"
                            : gap.note.gap === "unsupported" ? "link" : gap.note.gap === "cycle" ? "warning" : "muted-person"
                        hint: gap.note.loading ? qsTr("Loading earlier conversation")
                            : gap.note.ancestorLimit ? qsTr("Earlier conversation")
                            : gap.earlier ? qsTr("Load earlier conversation")
                            : gap.spam ? qsTr("Suspected spam")
                            : gap.wordMatch ? qsTr("Contains a muted word")
                            : gap.mutedGap ? qsTr("Muted account")
                            : gap.note.gap === "deleted" ? qsTr("Note deleted by its author")
                            : gap.note.gap === "unsupported" ? qsTr("Open parent in browser")
                            : gap.note.gap === "cycle" ? qsTr("Invalid reply chain") : qsTr("Parent note hidden")
                        enabled: !gap.note.loading
                        tint: !enabled ? "transparent" : hovered ? win.blue : gap.earlier ? win.rail
                            : gap.spam ? Qt.alpha(win.muted, 0.65) : gap.mutedGap ? win.moderation : win.muted
                        onClicked: gap.explain()
                        BusyIndicator {
                            anchors.centerIn: parent
                            width: 20; height: 20
                            running: !!gap.note.loading
                            visible: running
                        }
                    }
                    IconButton {
                        x: 67; y: reason.y
                        visible: gap.cached
                        glyph: "eye"
                        selected: gap.revealed
                        Accessible.checkable: true
                        Accessible.checked: gap.revealed
                        hint: gap.spam ? (selected ? qsTr("Hide suspected spam reply") : qsTr("Show suspected spam reply"))
                            : gap.mutedGap ? (selected ? qsTr("Hide this reply") : qsTr("Show this reply"))
                            : selected ? qsTr("Hide cached version") : qsTr("Show cached version")
                        onClicked: gap.activate()
                    }
                    IconButton {
                        x: gap.cached ? 115 : 67
                        y: reason.y
                        visible: !!gap.note.moreBranch
                        glyph: "thread-more"
                        hint: qsTr("Load more replies")
                        tint: hovered ? win.blue : win.rail
                        onClicked: gap.host.expand()
                    }
                    Item {
                        id: preview
                        x: 72; y: mutedHeading.height + 56
                        width: parent.width - x - 22
                        height: gap.revealed && gap.cached ? cachedText.implicitHeight + 16 : 0
                        visible: height > 0
                        clip: true
                        onHeightChanged: if (gap.revealed && lane.selected && lane.keyboard && list.currentIndex === gap.host.index)
                            Qt.callLater(keepVisible)
                        function keepVisible() {
                            if (gap.revealed && list.currentIndex === gap.host.index)
                                list.positionViewAtIndex(gap.host.index, ListView.Contain)
                        }
                        Behavior on height { enabled: win.animate; NumberAnimation { duration: 180 } }
                        Column {
                            id: cachedText
                            width: parent.width
                            spacing: 8
                            Text {
                                width: parent.width
                                color: win.muted
                                font.pixelSize: win.unit * 0.84
                                wrapMode: Text.Wrap
                                textFormat: Text.PlainText
                                text: gap.mutedGap ? (gap.revealed && gap.cached ? gap.note.mutedName || gap.note.mutedAuthor : "")
                                    : qsTr("Cached version · Deleted by author")
                                TapHandler {
                                    enabled: gap.mutedGap && gap.revealed
                                    onTapped: win.go("profile", gap.note.mutedAuthor)
                                }
                            }
                            TextEdit {
                                width: parent.width
                                readOnly: true
                                selectByMouse: true
                                textFormat: TextEdit.PlainText
                                text: gap.cached && gap.revealed ? (gap.mutedGap ? gap.note.mutedText : gap.note.deletedText) : ""
                                wrapMode: TextEdit.Wrap
                                color: win.ink
                                font.pixelSize: win.unit
                            }
                        }
                    }
                }
                component PostRow: Item {
                    id: cell
                    required property var host
                    readonly property var note: host.note
                    readonly property var actionBar: actions.item
                    readonly property Item zapAnchor: actionBar?.zapAnchor || null
                    readonly property var actionPost: win.socialNote(note)
                    function firstLink() { return body.firstLink() }
                    function previewPhoto() { return body.previewPhoto() }
                    function openPreviewPhoto() { return body.openPreviewPhoto() }
                    readonly property int index: host.index
                    readonly property bool focusNote: host.focusNote
                    readonly property bool threaded: [1, 1111, 1244, 1222].includes(note.kind)
                        && (lane.view.mode === "thread" || !!note.railAbove || !!note.railBelow)
                    readonly property bool rootPost: threaded && !!note.conversationRoot
                    readonly property bool branch: threaded && !focusNote && !rootPost
                    readonly property bool railFromActions: !branch && (rootPost || !!note.railBelow || !!note.moreBranch)
                    readonly property real avatarTop: content.y + (articleDetail ? readerHeader.y + 6 : authorRow.y + authorPicture.y)
                    readonly property string translated: translations.revision && note.id ? translations.text(note.id) : ""
                    readonly property bool voice: (note.kind === 1222 || note.kind === 1244) && !!note.audio
                    readonly property bool appCard: !!note.catalog?.app && lane.view.mode !== "thread"
                        && lane.expandedId !== note.id && (!lane.selected || win.actionsFor !== note.id)
                    readonly property bool articleDetail: note.kind === 30023 && focusNote
                    readonly property bool article: note.kind === 30023 && !focusNote && !branch
                    property var selectedEditor: null
                    property var selectedNote: null
                    property bool contextHandled: false
                    readonly property string selection: selectedEditor?.visible && selectedNote?.id === selectedEditor.ownerId
                        ? selectedEditor.plainSelection : ""
                    readonly property var selectionRow: selection ? selectedNote : null
                    function selectText(row, editor) {
                        selectedNote = row
                        selectedEditor = editor
                        list.currentIndex = index
                    }
                    function context(row, editor, link, centered = false) {
                        if (!editor || editor.ownerId !== row.id) return
                        list.currentIndex = index
                        passageMenu.show(row, editor, link, win.canAct(row), translation.eligible(row, editor.plainSelection), centered)
                    }
                    readonly property var directory: collectionView.item
                    readonly property NoteDetails detailsPanel: detailsLoader.item as NoteDetails
                    readonly property int photoIndex: pictures?.currentIndex || 0
                    readonly property Photos pictures: {
                        const at = ordered.firstPhoto
                        if (at >= 0 && at < ordered.count) return (ordered.itemAt(at) as Loader)?.item as Photos
                        for (let i = 0; i < ordered.count; ++i) {
                            if (ordered.entries[i]?.type !== "quote") continue
                            const quote = (ordered.itemAt(i) as Loader)?.item as QuoteCard
                            if (quote?.pictures) return quote.pictures
                        }
                        return null
                    }
                    function canToggleText() { return body.canToggleText() }
                    function toggleText() { body.toggleText() }
                    function overCarousel(x, y) {
                        return !!pictures?.paging && pictures.contains(pictures.mapFromItem(page, x, y))
                    }
                    implicitHeight: alertRow.active ? alertRow.height : article ? tile.height + 40 : content.height + (cell.note.zap ? 40 : 2 * content.y)
                    Loader {
                        id: alertRow
                        z: 1
                        width: parent.width
                        active: !!cell.note.notification
                        visible: active
                        sourceComponent: Notification {
                            note: cell.note
                            viewport: list
                            delegateItem: cell.host
                            foreground: win.reading
                            expanded: lane.selected && win.actionsFor === cell.note.id && win.eligible(cell.note)
                            onReveal: win.togglePerson(cell.note.id, cell.note)
                            controls: Component {
                                PersonStrip { viewport: list; token: cell.note.id; person: cell.note; alert: true }
                            }
                            onActivate: {
                                if (win.actionsFor) { win.actionsFor = ""; return }
                                list.currentIndex = cell.index
                                win.openNote(cell.note)
                            }
                            onProfile: key => {
                                list.currentIndex = cell.index
                                win.go("profile", key)
                            }
                        }
                    }
                    Rectangle {
                        visible: !!cell.note.railBelow || more.visible
                        x: list.railX - width / 2
                        // Only indented replies leave a clear path below the avatar.
                        y: !cell.railFromActions ? cell.avatarTop + authorPicture.height
                            : !content.visible || !actions.visible ? parent.height
                            : content.y + actions.y + (more.visible ? 0 : list.actionHeight / 2 + 8)
                        width: 2
                        height: Math.max(0, (more.visible ? more.y : parent.height) - y)
                        color: win.rail
                    }
                    Rectangle {
                        visible: more.visible && !!cell.note.railBelow
                        x: list.railX - width / 2
                        y: more.y + more.height / 2 + 10
                        width: 2
                        height: Math.max(0, parent.height - y)
                        color: win.rail
                    }
                    IconButton {
                        id: more
                        visible: !!cell.note.moreBranch
                        x: list.railX - width / 2
                        y: content.y + actions.y + actions.height - height
                        z: 1
                        glyph: "thread-more"
                        hint: qsTr("Load more replies")
                        tint: hovered ? win.blue : win.rail
                        onClicked: cell.host.expand()
                    }
                    TapHandler {
                        enabled: !cell.note.notification
                        acceptedButtons: Qt.RightButton
                        onPressedChanged: if (pressed) cell.contextHandled = false
                        onTapped: Qt.callLater(() => {
                            if (!cell || cell.contextHandled || !win.reading) return
                            list.currentIndex = cell.index
                            if (cell.selection) cell.context(cell.selectionRow, cell.selectedEditor, "")
                            else postMenu.openFor(cell.actionPost || cell.note)
                        })
                    }
                    MouseArea {
                        anchors.fill: parent
                        onClicked: {
                            list.currentIndex = cell.index
                            win.openNote(cell.note)
                        }
                    }
                    readonly property real avatarInset: bar.floating && !lane.gutters && !list.inset && index === 0 ? 48 : 0
                    Column {
                        id: tile
                        x: list.postMargin; y: 16
                        width: parent.width - 2 * x
                        visible: cell.article
                        spacing: 12
                        Attribution {
                            width: tile.width - cell.avatarInset
                            people: cell.note.reposters || []
                        }
                        Loader {
                            width: tile.width - cell.avatarInset
                            active: cell.article
                            sourceComponent: ArticleHeader {
                                viewport: list
                                note: cell.note
                                token: cell.note.id
                                delegateItem: cell.host
                                translated: !!cell.translated
                            }
                        }
                        Loader {
                            width: tile.width
                            visible: active
                            active: cell.article
                            sourceComponent: ArticleSummary {
                                note: cell.note
                                translated: cell.translated
                                unit: win.unit
                            }
                        }
                    }
                    Column {
                        id: content
                        visible: !cell.article && !alertRow.active
                        x: list.postMargin
                        y: cell.threaded || cell.note.zap ? 10 : 16
                        width: parent.width - 2 * x
                        spacing: cell.articleDetail ? 16 : 8
                        Attribution {
                            x: cell.note.railAbove ? 48 : 0
                            width: content.width - x - cell.avatarInset
                            people: cell.note.reposters || []
                        }
                        Loader {
                            width: content.width
                            active: !!cell.note.zap && !alertRow.active
                            visible: active
                            sourceComponent: ZapActivity {
                                zap: cell.note.zap || ({})
                                viewport: list
                                delegateItem: cell.host
                                foreground: win.reading
                                note: cell.note
                                onProfile: key => win.go("profile", key)
                            }
                        }
                        Loader {
                            id: readerHeader
                            width: parent.width - cell.avatarInset
                            active: cell.articleDetail
                            visible: active
                            sourceComponent: ArticleHeader {
                                viewport: list
                                note: cell.note
                                token: cell.note.id
                                delegateItem: cell.host
                                translated: !!cell.translated
                                reader: true
                            }
                        }
                        RowLayout {
                            id: authorRow
                            visible: !cell.articleDetail && !cell.note.zap && !lane.tracker && !cell.appCard
                            width: parent.width - cell.avatarInset
                            height: Math.max(40, implicitHeight)
                            spacing: 10
                            Avatar {
                                id: authorPicture
                                person: cell.note
                                PersonTap { token: cell.note.id; person: cell.note; onOpen: win.go("profile", cell.note.author) }
                            }
                            PersonStrip { viewport: list; token: cell.note.id; person: cell.note }
                            AuthorName {
                                viewport: list
                                person: cell.note
                                token: cell.note.id
                                font.pixelSize: win.unit * 0.94
                            }
                            AbstractButton {
                                id: badge
                                readonly property var matches: cell.note.matchedTags || []
                                visible: matches.length > 0
                                implicitHeight: 24
                                implicitWidth: Math.min(112, badgeTitle.implicitWidth + extra.implicitWidth + 16)
                                Layout.maximumWidth: 112
                                padding: 6
                                verticalPadding: 3
                                focusPolicy: Qt.NoFocus
                                Accessible.name: matches.join(", ")
                                onClicked: sources.show(matches, true)
                                background: Rectangle {
                                    radius: 6
                                    color: win.blue
                                    opacity: badge.hovered ? 0.2 : 0.1
                                }
                                contentItem: RowLayout {
                                    spacing: 4
                                    Text {
                                        id: badgeTitle
                                        Layout.fillWidth: true
                                        text: "#" + (badge.matches[0] || "")
                                        textFormat: Text.PlainText
                                        color: win.blue
                                        font.pixelSize: win.unit * 0.8
                                        elide: Text.ElideRight
                                    }
                                    Text {
                                        id: extra
                                        text: badge.matches.length > 1 ? "+" + (badge.matches.length - 1) : ""
                                        color: win.blue
                                        font.pixelSize: win.unit * 0.8
                                    }
                                }
                            }
                            Loader {
                                active: !!cell.note.pending
                                visible: active
                                Layout.rightMargin: -6
                                sourceComponent: DeliveryIndicator {
                                    row: cell.host
                                    viewport: list
                                    publishing: !!cell.note.publishing
                                    foreground: win.reading
                                    tint: win.muted
                                }
                            }
                            LanguageButton { row: cell.note; showing: !!cell.translated }
                            NoteTimestamp {
                                viewport: list
                                delegateItem: cell.host
                                foreground: win.reading
                                seconds: cell.note.time || 0
                                eventId: cell.note.id
                                font.pixelSize: win.unit * 0.82
                            }
                        }
                        Item {
                            id: parentHint
                            readonly property string summary: win.summary(cell.note)
                            property string last: ""
                            property real shown: 0
                            onSummaryChanged: {
                                if (summary) last = summary
                                shown = summary ? 1 : 0
                            }
                            Component.onCompleted: {
                                if (summary) last = summary
                                else if (cell.focusNote && list.previousSummary && win.animate) {
                                    last = list.previousSummary
                                    fade.start()
                                }
                            }
                            NumberAnimation {
                                id: fade
                                target: parentHint
                                property: "shown"
                                from: 1; to: 0
                                duration: 180
                            }
                            Behavior on shown {
                                enabled: win.animate
                                NumberAnimation { duration: 180 }
                            }
                            x: body.x
                            width: parent.width - x
                            height: parentRow.implicitHeight * shown
                            visible: shown > 0
                            opacity: shown
                            clip: true
                            ReplyContext {
                                id: parentRow
                                anchors.fill: parent
                                authorName: cell.note.parentName || ""
                                excerpt: cell.note.parentExcerpt || ""
                                fallback: parentHint.last
                                navigable: !!parentHint.summary
                                glyph: cell.note.parentIcon || "reply"
                                url: cell.note.parentUrl || ""
                                loading: !!cell.note.parentPending
                                accent: win.blue
                                muted: win.muted
                                textSize: win.unit * 0.88
                                onActivated: {
                                    if (!win.readerAvailable) return
                                    win.activateColumn(lane.slot)
                                    win.openParent(cell.note)
                                }
                            }
                        }
                        Loader {
                            width: parent.width
                            active: !!cell.note.issue
                            visible: active
                            sourceComponent: IssueBadge {
                                issue: cell.note.issue || ({})
                                stateCode: cell.note.issueStatus || 1630
                                onBrowse: address => win.openTracker(address)
                            }
                        }
                        Loader {
                            x: -content.x
                            width: cell.width
                            visible: active
                            active: cell.articleDetail && !!cell.note.photo
                            sourceComponent: ArticleCover {
                                note: cell.note
                                reader: true
                                unit: win.unit
                                onOpen: win.showAlbum(cell.note)
                            }
                        }
                        Text {
                            width: parent.width
                            visible: !!text && !cell.voice && !(cell.articleDetail && cell.note.photo)
                            maximumLineCount: cell.note.issue && !cell.focusNote ? 2 : 2147483647
                            elide: Text.ElideRight
                            text: cell.note.title || ""
                            textFormat: Text.PlainText
                            font.pixelSize: win.unit * (cell.articleDetail ? 2 : cell.focusNote ? 1.65 : 1.18)
                            font.weight: cell.articleDetail ? Font.Medium : Font.DemiBold
                            color: win.ink; wrapMode: Text.Wrap
                        }
                        RecipeDetails {
                            x: -content.x
                            width: cell.width
                            visible: hasDetails
                            note: cell.articleDetail ? cell.note : ({})
                            reader: true
                            unit: win.unit
                        }
                        Text {
                            width: parent.width
                            visible: !!text
                            textFormat: Text.PlainText
                            text: cell.articleDetail ? "" : [cell.note.comment, cell.note.status, cell.note.prep ? qsTr("Prep %1").arg(cell.note.prep) : "",
                                cell.note.cook ? qsTr("Cook %1").arg(cell.note.cook) : "",
                                cell.note.servings ? qsTr("Serves %1").arg(cell.note.servings) : ""].filter(Boolean).join("  ·  ")
                            font.pixelSize: win.unit
                            color: win.muted; wrapMode: Text.Wrap
                        }
                        Row {
                            spacing: 12
                            visible: !!cell.note.reaction
                            ControlsImpl.IconImage {
                                id: likeIcon
                                visible: cell.note.reaction === "+"
                                source: "qrc:/icons/heart-filled.svg"
                                sourceSize: Qt.size(24, 24)
                                color: win.blue
                                Accessible.name: qsTr("Liked")
                            }
                            Text {
                                visible: !likeIcon.visible && !reactionIcon.visible
                                text: cell.note.reaction || ""
                                textFormat: Text.PlainText
                                font.pixelSize: win.unit * 1.6
                                width: Math.min(implicitWidth, content.width - 80)
                                maximumLineCount: 1
                                elide: Text.ElideRight
                                color: win.blue
                            }
                            RemoteImage {
                                id: reactionIcon
                                requestUrl: backend.imageSource(cell.note.reactionImage || "")
                                sourceSize: Qt.size(96,96)
                                width: 28; height: 28
                                fillMode: Image.PreserveAspectFit
                                visible: status === Image.Ready && implicitWidth > 1
                            }
                            Text {
                                anchors.verticalCenter: parent.verticalCenter
                                visible: !cell.note.quotes?.length
                                text: qsTr("Open post")
                                color: win.blue
                                TapHandler { onTapped: win.openNote(cell.note) }
                            }
                        }
                        Loader {
                            id: collectionView
                            width: content.width
                            active: !!cell.note.collection
                            visible: active
                            sourceComponent: Collection {
                                collection: cell.note.collection || ({})
                                identityDetails: verification
                                foreground: win.reading
                                outerTop: cell.host.y + content.y + collectionView.y - list.contentY
                                outerHeight: list.height
                                covered: list.cover
                                expanded: cell.focusNote
                                onThread: id => win.go("thread", id)
                                onProfile: key => win.go("profile", key)
                                onBookmark: entry => win.openBookmark(entry)
                                onBookmarkWindow: (listId, first) => { if (lane.selected) backend.focusBookmarks(listId, first) }
                                onVisibleKeys: keys => backend.requestContacts(keys)
                            }
                        }
                        Loader {
                            width: content.width
                            active: !!cell.note.catalog
                            visible: active
                            sourceComponent: Catalog {
                                catalog: cell.note.catalog || ({})
                                current: lane.selected && win.picked && cell.host.ListView.isCurrentItem
                                expanded: cell.focusNote
                                unit: win.unit
                                onThread: id => win.go("thread", id)
                                onProfile: key => win.go("profile", key)
                                onGallery: (photos, index) => win.showCatalog(cell.note, photos, index)
                            }
                        }
                        RowLayout {
                            width: parent.width
                            visible: !!cell.note.podcast?.reaction
                            spacing: 8
                            ControlsImpl.IconImage {
                                source: "qrc:/icons/heart-filled.svg"
                                sourceSize: Qt.size(18, 18)
                                color: win.blue
                            }
                            Text {
                                Layout.fillWidth: true
                                color: win.muted
                                textFormat: Text.PlainText
                                elide: Text.ElideRight
                                text: !cell.note.podcast?.emoji || cell.note.podcast.emoji === "+" ? qsTr("Liked") : cell.note.podcast.emoji
                                font.weight: Font.Medium
                            }
                            Accessible.role: Accessible.Button
                            Accessible.name: qsTr("Open profile")
                            Accessible.onPressAction: win.go("profile", cell.note.podcast.author)
                            TapHandler { onTapped: win.go("profile", cell.note.podcast.author) }
                        }
                        Text {
                            width: parent.width
                            visible: !!cell.note.issue && !cell.focusNote && !!text
                            text: cell.note.issue ? cell.translated || cell.note.text || "" : ""
                            textFormat: Text.PlainText
                            maximumLineCount: 4
                            elide: Text.ElideRight
                            wrapMode: Text.Wrap
                            color: win.muted
                            font.pixelSize: win.unit
                            lineHeight: 1.16
                            TapHandler { onTapped: win.openNote(cell.note) }
                        }
                        Loader {
                            id: claim
                            x: body.x
                            width: body.width
                            active: !!cell.note.attestation && !alertRow.active
                            visible: active
                            sourceComponent: AttestationCard {
                                note: cell.note
                                compact: !cell.focusNote
                                controller: playback
                                unit: win.unit
                                onActivated: {
                                    list.currentIndex = cell.index
                                    win.openNote(cell.note)
                                }
                                onNavigate: key => win.openReference(key)
                                onProfile: key => win.go("profile", key)
                                onLink: url => body.navigate(url)
                                onTextSelected: (entry, editor) => cell.selectText(entry, editor)
                                onContextHandled: cell.contextHandled = true
                                onContextRequested: (entry, editor, link) => cell.context(entry, editor, link)
                                onCopied: win.notify(qsTr("Copied"))
                            }
                        }
                        LinkBody {
                            id: body
                            invoicePayments: invoices
                            invoiceView: list
                            quoteBuilder: quoteFactory
                            quotes: cell.note.quotes || []
                            previewLines: cell.focusNote ? 0 : 12
                            expanded: lane.unfolded.includes(noteId)
                            onToggleRequested: {
                                list.currentIndex = cell.index
                                lane.toggleProse(noteId)
                            }
                            noteId: cell.note.id
                            x: cell.branch ? 48 : 0
                            width: parent.width - x
                            visible: parts.length > 0
                            unit: win.unit * (cell.focusNote && !cell.articleDetail && !cell.note.highlight ? 1.25 : 1)
                            previews: preferences.linkPreviews
                            parts: claim.active || cell.article || alertRow.active || (cell.note.issue && !cell.focusNote) ? []
                                : cell.translated ? backend.translatedParts(cell.note, cell.translated) : cell.note.parts || []
                            onTextSelected: editor => cell.selectText(cell.note, editor)
                            onContextHandled: cell.contextHandled = true
                            onContextRequested: (editor, link) => cell.context(cell.note, editor, link)
                            onCopied: win.notify(qsTr("Copied"))
                            mentions: cell.note.mentions || ({})
                            selected: lane.selected && cell.host.ListView.isCurrentItem
                            controller: playback
                            onActivated: {
                                list.currentIndex = cell.index
                                win.openNote(cell.note)
                            }
                            onGallery: url => {
                                const at = cell.articleDetail ? cell.note.photos.indexOf(url) : -1
                                if (at >= 0) win.showAlbum(cell.note, at)
                                else win.showAlbum({photos: [url]})
                            }
                            onNavigate: link => win.openTextLink(link)
                        }
                        Loader {
                            width: content.width
                            active: cell.focusNote && !!cell.note.catalog?.app
                            visible: active
                            sourceComponent: RowLayout {
                                spacing: 4
                                AppLink {
                                    destination: cell.note.catalog?.website || ""
                                    glyph: "home"
                                    label: qsTr("Open app website")
                                    keys: "Alt+W"
                                    current: lane.selected && win.picked && cell.host.ListView.isCurrentItem
                                }
                                AppLink {
                                    destination: cell.note.catalog?.repository || ""
                                    glyph: "github"
                                    label: qsTr("Open source repository")
                                    keys: "Alt+G"
                                    current: lane.selected && win.picked && cell.host.ListView.isCurrentItem
                                }
                                Text {
                                    Layout.fillWidth: true
                                    Layout.minimumWidth: 0
                                    text: cell.note.catalog?.license || ""
                                    textFormat: Text.PlainText
                                    color: win.muted
                                    font.pixelSize: win.unit * 0.8
                                    elide: Text.ElideRight
                                }
                            }
                        }
                        Component {
                            id: quoteFactory
                            ReaderQuote {
                                columnPane: lane
                                viewport: list
                                delegateItem: cell.host
                                ownerToken: cell.note.id
                                readonly property var hostLoader: parent
                                entry: hostLoader?.entry || ({})
                                translated: entry.zapTarget && translations.revision && entry.id ? translations.text(entry.id) : ""
                                footer: entry.zapTarget && win.canAct(cell.actionPost) ? actionFactory : null
                                selected: lane.selected && cell.host.ListView.isCurrentItem
                                onTextSelected: (row, editor) => cell.selectText(row, editor)
                                onContextHandled: cell.contextHandled = true
                                onContextRequested: (row, editor, link) => cell.context(row, editor, link)
                            }
                        }
                        Text {
                            width: parent.width
                            text: cell.note.source || ""
                            visible: !!text
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                            color: win.blue
                            TapHandler { onTapped: Qt.openUrlExternally(cell.note.source) }
                        }
                        Loader {
                            x: body.x
                            width: body.width
                            visible: active
                            active: !alertRow.active && cell.voice
                            sourceComponent: VoiceNote {
                                note: cell.note
                                controller: playback
                                selected: lane.selected && cell.host.ListView.isCurrentItem
                                compact: !cell.focusNote
                                unit: win.unit
                                onGallery: url => body.gallery(url)
                            }
                        }
                        Repeater {
                            id: ordered
                            readonly property int firstPhoto: entries.findIndex(entry => entry.type === "photo")
                            readonly property var entries: {
                                const note = cell.note
                                if (alertRow.active) return []
                                if (note.blocks) return note.blocks
                                const entries = []
                                if (note.zap) {
                                    if (note.photos?.length) entries.push({type: "photo"})
                                    if (note.quotes?.[0]?.zapTarget || note.quotes?.[0]?.unresolved) entries.push({type: "quote", index: 0})
                                    return entries
                                }
                                if (!note.markdown)
                                    for (let i = 0; i < (note.quotes?.length || 0); ++i)
                                        entries.push({type: "quote", index: i})
                                if (!cell.article && !cell.articleDetail && note.photos?.length)
                                    entries.push({type: "photo"})
                                if (!cell.voice && note.clip)
                                    entries.push({type: "video", key: note.clip, poster: note.poster,
                                                  ratio: note.videoRatio, hls: note.hls})
                                if (!cell.voice && note.audio)
                                    entries.push({type: "audio", key: note.audio, poster: note.poster})
                                return entries
                            }
                            model: entries.length
                            delegate: Loader {
                                id: slot
                                required property int index
                                readonly property var block: ordered.entries[index] || ({})
                                readonly property var entry: cell.note.quotes?.[block.index] || ({})
                                x: body.x
                                width: body.width
                                active: !!block.type && !(preferences.carousel && block.type === "photo" && index !== ordered.firstPhoto)
                                visible: active
                                sourceComponent: block.type === "quote" ? quoteFactory
                                               : block.type === "photo" ? photoFactory : clipFactory
                                Component {
                                    id: photoFactory
                                    Photos {
                                        viewport: list
                                        delegateItem: cell.host
                                        foreground: win.reading
                                        readonly property bool single: !preferences.carousel && slot.block.photoIndex !== undefined
                                        mediaInfo: cell.note.mediaInfo || ({})
                                        startIndex: single ? slot.block.photoIndex : 0
                                        total: cell.note.photos?.length || 0
                                        photos: single ? [slot.block.key] : cell.note.photos || []
                                        noteId: cell.note.id
                                        carousel: preferences.carousel
                                        rememberedUrl: lane.photoSelections[noteId] || ""
                                        onSelected: url => lane.rememberPhoto(noteId, url)
                                        galleryNote: lane.selected ? gallery.note.id || gallery.note.receiptId || "" : ""
                                        galleryUrl: gallery.current
                                        onOpen: at => win.showAlbum(cell.note, single ? slot.block.photoIndex : at)
                                    }
                                }
                                Component {
                                    id: clipFactory
                                    Clip {
                                        noteId: cell.note.id
                                        audioOnly: slot.block.type === "audio"
                                        hls: !!slot.block.hls
                                        sourceUrl: slot.block.key || ""
                                        description: cell.note.mediaInfo?.[sourceUrl]?.alt || ""
                                        declaredRatio: slot.block.ratio || 0
                                        artist: cell.note.name || ""
                                        avatar: cell.note.avatar ? backend.imageSource(cell.note.avatar) : ""
                                        poster: backend.imageSource(slot.block.poster || "")
                                        controller: playback
                                        selected: lane.selected && cell.host.ListView.isCurrentItem
                                    }
                                }
                            }
                        }
                        Loader {
                            x: body.x
                            width: body.width
                            active: cell.note.kind === 1068
                            visible: active
                            sourceComponent: Poll {
                                poll: cell.note.poll || ({})
                                pending: account.pending("vote", cell.note.id)
                                busy: account.busy || pending
                                current: lane.selected && win.picked && cell.host.ListView.isCurrentItem
                                onVote: choices => account.sendPoll(cell.note, choices)
                                onProfile: key => win.go("profile", key)
                                id: pollCard
                                onVotersOpenChanged: {
                                    if (votersOpen) win.pollOverlay = pollCard
                                    else if (win.pollOverlay === pollCard) win.pollOverlay = null
                                }
                            }
                        }
                        Loader {
                            id: detailsLoader
                            x: body.x
                            width: body.width
                            active: lane.expandedId === cell.note.id && win.canAct(cell.note)
                            visible: active
                            sourceComponent: NoteDetails {
                                id: details
                                note: cell.note
                                current: lane.selected && win.picked && cell.host.ListView.isCurrentItem
                                onRevealRelays: {
                                    const bottom = details.mapToItem(list, 0, details.height).y
                                    const shift = Math.max(list.cover + 32, Math.min(bottom, list.height - 8))
                                    if (bottom === shift) return
                                    list.pinHeader = false
                                    list.contentY += bottom - shift
                                    list.returnToBounds()
                                }
                                onProfile: key => win.go("profile", key)
                                onOpenApp: address => win.openReference(address)
                                onCopyRelay: relay => { backend.copyRelay(relay); win.notify(qsTr("Copied")) }
                            }
                        }
                        Loader {
                            id: actions
                            active: win.canAct(cell.note) && !lane.tracker && !cell.appCard
                            visible: active
                            // The 20 px icon's tail sits 8 px left of center.
                            x: more.visible ? 48 : cell.railFromActions ? 8 : body.x - 8
                            width: parent.width - x + 8
                            sourceComponent: actionFactory
                        }
                        Component {
                            id: actionFactory
                            Item {
                                id: barActions
                                property alias zapAnchor: zapButton
                                readonly property var post: cell.actionPost || ({})
                                enabled: win.canAct(cell.actionPost)
                                // Keep counts with their actions when a narrow thread
                                // or a large total needs a second row.
                                readonly property real middleWidth: post.zapTarget ? 0 : detailsButton.width
                                readonly property bool wrap: leftActions.implicitWidth + middleWidth
                                    + rightActions.implicitWidth > width
                                readonly property int rowHeight: list.actionHeight
                                implicitHeight: rowHeight * (wrap ? 2 : 1)
                                RowLayout {
                                    id: leftActions
                                    width: Math.min(implicitWidth, Math.max(0, barActions.width - barActions.middleWidth))
                                    height: barActions.rowHeight
                                    spacing: 0
                                    IconButton {
                                        glyph: "chat"
                                        icon.width: 20
                                        icon.height: 20
                                        Layout.minimumWidth: 36
                                        Layout.preferredWidth: 36
                                        Layout.preferredHeight: list.actionHeight
                                        hint: qsTr("Reply")
                                        onClicked: account.reply(cell.selectionRow || barActions.post, cell.selection)
                                    }
                                    ActivityCount { note: barActions.post; category: "replies"; label: qsTr("Replies") }
                                    Item { Layout.preferredWidth: barActions.width < 404 ? 12 : 18 }
                                    SocialButton {
                                        viewport: list
                                        row: cell.host
                                        progress: account.pending("repost", barActions.post.id) ? qsTr("Waiting for approval") : ""
                                        pending: !!progress || !!barActions.post.pendingRepost
                                        publishing: !!barActions.post.publishingRepost
                                        glyph: "repost"
                                        id: repostButton
                                        Layout.preferredWidth: 36
                                        targetId: barActions.post.id || ""
                                        selected: account.repostPreview(barActions.post)
                                        hint: (selected ? qsTr("Undo repost") : qsTr("Repost")) + " (T) · " + qsTr("Right-click to quote")
                                        onActivate: account.quickRepost(barActions.post)
                                        RightClick { targetId: barActions.post.id || ""; onTriggered: account.quote(barActions.post) }
                                        onTargetIdChanged: { turn.stop(); contentItem.rotation = 0 }
                                        Connections {
                                            target: account
                                            function onRepostChanged(id) {
                                                if (win.animate && id === repostButton.targetId) turn.restart()
                                            }
                                        }
                                        SequentialAnimation {
                                            id: turn
                                            NumberAnimation {
                                                target: repostButton.contentItem; property: "rotation"
                                                from: 0; to: 378; duration: 280
                                                easing.type: Easing.BezierSpline; easing.bezierCurve: [0.4, 0, 0.2, 1, 1, 1]
                                            }
                                            NumberAnimation {
                                                target: repostButton.contentItem; property: "rotation"
                                                to: 360; duration: 100
                                                easing.type: Easing.BezierSpline; easing.bezierCurve: [0.4, 0, 0.2, 1, 1, 1]
                                            }
                                        }
                                    }
                                    ActivityCount { note: barActions.post; category: "reposts"; activeTint: repostButton.selected; label: qsTr("Reposts") }
                                }
                                IconButton {
                                    id: detailsButton
                                    visible: !barActions.post.zapTarget
                                    x: barActions.wrap ? parent.width - width
                                        : Math.max(leftActions.width, Math.min((parent.width - width) / 2, rightActions.x - width))
                                    y: (barActions.rowHeight - height) / 2
                                    glyph: "expand"
                                    icon.width: 17
                                    icon.height: 17
                                    opacity: hovered ? 1 : 0.6
                                    rotation: lane.expandedId === barActions.post.id ? 180 : 0
                                    hint: lane.expandedId === barActions.post.id ? qsTr("Hide note details") : qsTr("Show note details")
                                    onClicked: {
                                        list.currentIndex = cell.index
                                        win.toggleDetails(barActions.post)
                                    }
                                }
                                RowLayout {
                                    id: rightActions
                                    width: Math.min(implicitWidth, barActions.width)
                                    height: barActions.rowHeight
                                    anchors.right: parent.right
                                    anchors.bottom: parent.bottom
                                    spacing: 0
                                    SocialButton {
                                        viewport: list
                                        row: cell.host
                                        progress: account.pending("reaction", barActions.post.id) ? qsTr("Waiting for approval") : ""
                                        pending: !!progress || !!barActions.post.pendingReaction
                                        publishing: !!barActions.post.publishingReaction
                                        id: heartButton
                                        targetId: barActions.post.id || ""
                                        Layout.preferredWidth: 36
                                        glyph: "heart"
                                        selected: !!feedReaction.note.ownReaction
                                        hint: (selected ? qsTr("Undo reaction") : qsTr("Quick like · 🧡")) + " (V) · " + qsTr("Right-click to choose a reaction")
                                        icon.source: selected ? "" : "qrc:/icons/heart.svg"
                                        onActivate: account.quickReaction(barActions.post)
                                        RightClick { targetId: barActions.post.id || ""; onTriggered: account.reactionMenu(barActions.post, heartButton) }
                                        OwnReaction {
                                            id: feedReaction
                                            anchors.centerIn: parent
                                            session: account
                                            targetId: barActions.post.id || ""
                                            note: account.reactionPreview(barActions.post)
                                        }
                                    }
                                    ActivityCount { note: barActions.post; category: "reactions"; label: qsTr("Reactions") }
                                    Item { Layout.preferredWidth: barActions.width < 404 ? 12 : 18 }
                                    NoteButton {
                                        id: zapButton
                                        Layout.preferredWidth: 36
                                        glyph: "bolt"
                                        icon.source: ""
                                        hint: noteBolt.label
                                        targetId: barActions.post.id || ""
                                        onActivate: account.tapZap(barActions.post)
                                        RightClick { targetId: barActions.post.id || ""; onTriggered: account.zapMenu(barActions.post, zapButton) }
                                        ZapBolt {
                                            id: noteBolt
                                            visible: !gallery.visible
                                            anchors.centerIn: parent
                                            session: account
                                            note: barActions.post
                                            tint: zapButton.tint
                                            foreground: win.reading
                                            viewport: list
                                            row: cell.host
                                        }
                                    }
                                    ActivityCount { note: barActions.post; category: "zaps"; label: qsTr("sats in verified receipts") }
                                }
                            }
                        }
                    }
                }
                footer: Item {
                    width: list.width
                    height: lane.view.mode === "thread" ? 0 : alerts.visible && !list.count ? 120 : 72
                    IconButton {
                        id: emptyAlerts
                        anchors.centerIn: parent
                        visible: alerts.visible && !list.count && !loading.pending
                            && (loading.searching || (!lane.details.problem && !lane.details.offline && !lane.details.hidden))
                        glyph: loading.searching ? "search" : "bell"
                        hint: loading.searching ? qsTr("No matching notifications") : qsTr("No notifications")
                        icon.width: 24
                        icon.height: 24
                        onClicked: loading.searching ? alerts.focusSearch() : win.refreshFeed()
                    }
                    ReaderIndicator {
                        details: lane.details
                        anchors.centerIn: parent
                        visible: !list.count && loading.belowHeader && !emptyAlerts.visible
                            && !loading.pending && (lane.details.hidden || !!lane.details.problem || lane.details.offline)
                    }
                    IconButton {
                        anchors.centerIn: parent
                        visible: lane.tracker && !!lane.view.profile.moreIssues
                        glyph: "expand"
                        hint: qsTr("Load 100 more issues")
                        onClicked: win.browseIssues(lane.issueFilter, lane.issueCount + 100)
                    }
                    BusyIndicator {
                        anchors.centerIn: parent
                        width: 28
                        height: 28
                        running: !!lane.view.profile.loadingHistory || (loading.pending && loading.belowHeader)
                        visible: running
                        Accessible.name: loading.pending ? qsTr("Loading notes") : qsTr("Loading older notes")
                    }
                }
            }
            Search {
                id: searchPage
                visible: lane.lookup
                feed: true
                people: true
                foreground: lane.selected && win.active && win.clearReader && !win.introducing
                identityDetails: verification
                anchors.fill: parent
                anchors.topMargin: 8
                accountSpace: lane.gutters ? 0 : 48
                anchors.leftMargin: 16
                anchors.rightMargin: 16
                anchors.bottomMargin: categories.height
                onExternal: pointer => win.openExternalPointer(pointer)
                onSubmit: query => win.go("search", query)
                onProfile: key => win.go("profile", key)
            }
            Rectangle {
                id: refreshIndicator
                z: 5
                anchors.horizontalCenter: list.horizontalCenter
                y: (lane.profilePage ? bar.y + bar.height : list.cover) + 10
                width: 40
                height: width
                radius: 20
                color: win.panel
                border.width: 1
                border.color: Qt.alpha(win.blue, 0.24)
                readonly property real fraction: Math.min(1, list.pull / 64)
                visible: list.refreshing ? list.count > 0 && !defer.running : list.pull > 8
                scale: !win.animate || list.refreshing ? 1 : 0.65 + 0.35 * fraction
                Accessible.role: Accessible.ProgressBar
                Accessible.name: list.refreshing ? qsTr("Loading notes") :
                    list.releaseToRefresh ? qsTr("Release to refresh") : qsTr("Pull to refresh")
                Timer { id: defer; interval: 150 }
                Connections {
                    target: list
                    function onRefreshingChanged() {
                        if (list.refreshing) defer.restart()
                        else defer.stop()
                    }
                }
                ControlsImpl.IconImage {
                    anchors.centerIn: parent
                    visible: !list.refreshing
                    source: "qrc:/icons/sync.svg"
                    sourceSize: Qt.size(22, 22)
                    color: list.releaseToRefresh ? win.blue : win.muted
                    rotation: win.animate ? -180 * (1 - refreshIndicator.fraction) : 0
                }
                BusyIndicator {
                    anchors.centerIn: parent
                    width: 30
                    height: width
                    running: refreshIndicator.visible && list.refreshing
                    visible: running
                }
            }
            ControlsImpl.IconImage {
                anchors.centerIn: list
                visible: lane.tracker && !list.count && !loading.running && !lane.details.hidden && !lane.details.offline && !backend.cacheError
                source: "qrc:/icons/bug-report.svg"
                sourceSize: Qt.size(24, 24)
                color: win.muted
                opacity: 0.4
                Accessible.role: Accessible.Graphic
                Accessible.name: qsTr("No matching issues")
            }
            Timer {
                interval: 1500
                running: loading.waiting && !loading.settled
                onTriggered: loading.settled = true
            }
            BusyIndicator {
                id: loading
                anchors.centerIn: parent
                width: 32
                height: 32
                visible: running
                readonly property bool belowHeader: lane.profilePage || lane.view.mode === "search" || alerts.visible
                readonly property bool searching: alerts.visible && !!alerts.query.trim()
                property bool settled: false
                readonly property bool waiting: alerts.visible && !list.count && !lane.view.profile.loadingFeed
                    && !backend.cacheError && !searching
                onWaitingChanged: settled = false
                running: pending && !belowHeader
                readonly property bool pending: !lane.lookup && !list.count && !backend.cacheError && !lane.details.hidden
                    && !searching
                    && (!!lane.view.profile.loadingFeed || (alerts.visible && !loading.settled))
                Accessible.name: qsTr("Loading notes")
            }
            ReaderIndicator {
                details: lane.details
                anchors.centerIn: list
                visible: !loading.belowHeader && !lane.lookup && !list.count && !loading.running
                    && (lane.details.hidden || !!lane.details.problem || lane.details.offline || lane.details.missing)
            }
            ReaderIndicator {
                details: lane.details
                anchors.right: parent.right
                anchors.bottom: composeFab.top
                anchors.rightMargin: composeFab.anchors.rightMargin
                visible: lane.selected && !lane.lookup && !!list.count && !!lane.details.problem && !lane.details.missing && !lane.details.hidden
            }
            ComposeButton {
                id: composeFab
                anchors.rightMargin: lane.gutters ? -62 : 12
                // Dock beside the selector in narrow windows, clear of the bolt.
                anchors.bottomMargin: !bar.floating || lane.multiple ? 16 : lane.gutters ? 80 : 6
                visible: lane.selected && !lane.tracker
                picture: lane.view.mode === "photos"
                opacity: list.moving || selector.interacting ? (bar.floating || lane.profilePage ? 0.4 : 0) : 1
                enabled: opacity > 0
                Behavior on opacity { NumberAnimation { duration: win.animate ? 180 : 0 } }
                onClicked: win.compose()
            }
        }
    }

    CommandKey {
        sequence: "Ctrl+Z"
        enabled: win.reading && !notices.empty
        onActivated: notices.latest("undo")
    }
    CommandKey {
        sequence: "Ctrl+Shift+N"
        enabled: win.reading && !notices.empty
        onActivated: notices.latest("draft")
    }
    Rectangle {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: (bar.floating ? 84 : 12) + playback.dockInset
        width: Math.min(win.width - 148, 420)
        height: listStatus.implicitHeight + 16
        color: win.panel
        radius: 16
        visible: win.reading && !!listEdits.status && notices.empty
        ListStatus {
            id: listStatus
            anchors.centerIn: parent
            width: parent.width - 24
            edits: listEdits
        }
    }
    NoticeStack {
        id: notices
        compose: composeFab
        column: win.readerAvailable && win.columnCount > 1 ? win.pane : null
        animate: win.animate
        bottomInset: (bar.floating ? categories.height : 0) + playback.dockInset
        reading: win.reading
        foreground: win.active
        surface: win.wash
        blue: win.blue
        ink: win.ink
        onUndo: edit => listEdits.reverse(edit)
        onRecover: draft => account.open(draft.mode, draft.row, "", draft.target)
    }

    component Sheet: Popup {
        anchors.centerIn: Overlay.overlay
        width: Math.min(win.width - 40, 480)
        padding: 22
        modal: true
        Overlay.modal: Rectangle { color: "#85000000" }
        focus: true
        background: Rectangle { color: win.panel; radius: 20 }
    }
    Sheet {
        id: firstFollow
        readonly property bool ready: listEdits.confirmCreate && !account.active && !issueForm.visible && !settingsSheet.visible
        onReadyChanged: if (ready) open()
        onClosed: if (listEdits.confirmCreate) listEdits.decide(false)
        Connections {
            target: listEdits
            function onConfirmCreateChanged() { if (!listEdits.confirmCreate) firstFollow.close() }
        }
        contentItem: ColumnLayout {
            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                text: qsTr("Create a public follow list with %1 as the first entry?").arg(listEdits.head?.label || "")
            }
            Label {
                Layout.fillWidth: true
                wrapMode: Text.WrapAnywhere
                textFormat: Text.PlainText
                color: win.muted
                text: listEdits.head?.target || ""
            }
            RowLayout {
                Layout.alignment: Qt.AlignRight
                Button { text: qsTr("Cancel"); onClicked: firstFollow.close() }
                Button { text: qsTr("Create list"); onClicked: listEdits.decide(true) }
            }
        }
    }
    component ReaderIndicator: IconButton {
        required property ReaderState details
        glyph: details.glyph
        hint: details.heading + " (Alt+D)"
        icon.width: 32
        icon.height: 32
        implicitWidth: 48
        implicitHeight: 48
        tint: details.problem ? win.moderation : hovered ? win.blue : win.muted
        onClicked: readerStatus.show(details)
    }
    ReaderStatus {
        id: readerStatus
        page: {
            if (win.tracker) return qsTr("Issues")
            if (backend.mode === "thread") return qsTr("Thread")
            const tab = selector.all.find(item => item[0] === selector.selectedPage)?.[2] || backend.mode
            return win.profilePage ? qsTr("Profile / %1").arg(tab) : tab
        }
        surface: win.panel
        ink: win.ink
        muted: win.muted
        accent: win.blue
        onRefresh: win.refreshFeed()
        onDraftReport: details => {
            issueForm.show(false, "", details)
            if (issueForm.visible) offered = false
        }
        property bool offered: false
        readonly property bool offerCrash: !!crashNotice.details && backend.loggedIn && !!account.pubkey
            && !account.active && !issueForm.visible && !issueForm.busy && !visible
        onOfferCrashChanged: if (offerCrash) Qt.callLater(offerNotice)
        function offerNotice() {
            if (!offerCrash || offered || shares.handoff) return
            offered = true
            showCrash(crashNotice.details)
        }
    }
    Popup {
        id: search
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(524, parent.width - 24)
        height: Math.min(quickSearch.implicitHeight + 2 * padding, parent.height - 24)
        padding: 18
        modal: true
        focus: true
        Overlay.modal: Rectangle { color: "#85000000" }
        background: Rectangle { radius: 22; color: win.panel }
        function show(people) {
            open()
            quickSearch.switchMode(people)
        }
        contentItem: Search {
            id: quickSearch
            foreground: search.visible && win.active && !verification.visible
            identityDetails: verification
            onExternal: pointer => win.openExternalPointer(pointer)
            onSubmit: query => { search.close(); win.go("search", query) }
            onProfile: key => { search.close(); win.go("profile", key) }
        }
    }
    Sheet {
        id: help
        objectName: "help"
        width: Math.min(win.width - 28, 768)
        height: Math.min(win.height - 36, 720)
        padding: 0
        property var pending: null
        property string source: ""
        function context() {
            return JSON.stringify([account.pubkey, win.pane.slot, backend.mode, backend.target,
                                   win.current.id, win.tile?.key, gallery.current])
        }
        function showCommands() {
            source = context()
            const actions = Commands.available()
            if (playback.current && !playback.current.audioOnly && actions.has("F"))
                actions.set("fullscreen", actions.get("F"))
            guide.commands = actions
            open()
        }
        onOpened: guide.start()
        onClosed: {
            const action = pending
            pending = null
            guide.commands = new Map()
            if (action && source === context()) Commands.run(action)
        }
        contentItem: ShortcutGuide {
            id: guide
            ink: win.ink
            muted: win.muted
            accent: win.blue
            onDismiss: help.close()
            onExecute: key => {
                if (help.pending) return
                help.pending = key
                help.close()
            }
        }
    }
    Album {
        id: gallery
        onShowCommands: help.showCommands()
        onCopied: win.notify(qsTr("Copied"))
        session: account
        covered: help.visible || account.active || issueForm.visible || appPicker.visible
        onOpenFile: asShare => appPicker.show(asShare)
        onAboutToHide: if (account.pubkey)
            win.pane.rememberPhoto(gallery.note.id || gallery.note.receiptId, gallery.current)
        onMoved: photoIndex => {
            const span = win.pane.view.gridColumns
            win.pane.gridColumn = photoIndex % span
            win.jump(Math.floor(photoIndex / span))
        }
        onAction: (command, row) => {
            if (command === "zap") { gallery.controls = true; account.tapZap(row) }
            else if (command === "chooseZap") account.zap(row)
            else if (command === "react") { gallery.controls = true; account.quickReaction(row) }
            else if (command === "emoji") account.react(row)
            else if (command === "profile") { close(); win.openPhotoAuthor(row.author) }
            else {
                win.pane.rememberPhoto(row.id, gallery.current)
                close()
                win.go("thread", row.id)
            }
        }
    }
}
