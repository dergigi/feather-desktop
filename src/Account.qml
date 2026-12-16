pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Controls.Material
import "NoticeContext.js" as NoticeContext

Item {
    id: self
    required property IdentityDetails identityDetails
    required property bool signingIssue
    readonly property var bridge: typeof accountBridge === "undefined" ? null : accountBridge
    readonly property bool active: sheet.visible || reports.visible || reactions.visible || zapChoices.visible
    // Let file inspection and clipboard encoding finish before saving the
    // draft. Only an upload started separately from Send can be cancelled.
    readonly property bool linkReady: !sheet.visible || ((!busy || uploadingDraft) && !closingDraft
        && (!writing || (editor.canSave && !editor.composing && !editor.pasting))
        && (mode !== "wallet" || (!secret.text && !qrScanner.scanning))
        && mode !== "review" && mode !== "zap")
    function closeForLink() {
        zapChoices.close()
        reactions.close()
        reports.close()
        sheet.close()
    }
    property string pubkey: ""
    property bool wallet: false
    property string quickGrant: ""
    required property string preferredServer
    property bool proofOfWork: true
    signal viewSettings()
    signal viewRecipient(string key)
    property var history: ({})
    property var review: ({})
    onQuickGrantChanged: zapChoices.close()
    onWalletChanged: {
        zapChoices.close()
        if (!wallet) history = ({})
    }
    property bool remembered: false
    property var interests: null
    function restoreInterests() {
        const list = backend.profile.lists?.["10015"]
        if (!pubkey || !interests || !list || list.pubkey !== pubkey) return
        const saved = interests
        interests = null
        if (list.id === saved.id && list.content) backend.unlock(list.id, saved.tags)
    }
    Component.onCompleted: {
        if (resuming) {
            mode = "login"
            send("resume")
        } else if (bridge && !bridge.preview) {
            open("login")
        }
    }
    property bool resuming: !!bridge?.hasSession
    function cancelResume() {
        if (!resuming) return
        bridge.send({action: "cancel"})
        awaitingBridge = false
        resuming = false
    }
    property string mode: ""
    property var row: ({})
    property string message: ""
    property string code: ""
    property bool uploadingDraft: false
    property bool closingDraft: false
    function closeDraft() {
        if (!uploadingDraft) { sheet.close(); return }
        // Keep the draft alive until the bridge has drained any receipts
        // that crossed the cancellation request on their way back.
        closingDraft = true
        if (!editor.cancelling) editor.cancelUpload()
    }
    property bool awaitingBridge: false
    // The bridge accepts one foreground signer request at a time, even
    // when the user has returned to the feed during approval.
    readonly property bool busy: awaitingBridge || deletingId.length > 0 || signingIssue
        || reports.stage === "checking" || reports.stage === "signing"
    readonly property string deletingId: postDeletion.target
    onPubkeyChanged: {
        quickGrant = ""
        zapChoices.close()
        reactions.close()
        qrScanner.stop()
        if (mode === "wallet") secret.clear()
        postDeletion.session(pubkey)
    }
    signal zapConfirmed(string id)
    signal actionNotice(string message, bool warning, string details)
    readonly property bool paying: tasks.zaps.length > 0
    function pending(lane, id) { return tasks.pending(lane, id) }
    signal reactionAdded(string id)
    signal repostChanged(string id)
    function repostPreview(note) {
        const job = tasks.jobs.find(item => item.lane === "repost" && item.id === note.id)
        return job ? job.target.action === "repost" : !!note.ownRepost
    }
    // Keep the preview separate from signed choices used for undo requests.
    function reactionPreview(note) {
        const queued = tasks.jobs.filter(job => job.lane === "reaction" && job.id === note.id)
        if (!queued.length) return note
        let choices = note.ownChoices || []
        for (const job of queued) {
            const [content, image] = JSON.parse(job.key)
            choices = choices.filter(item => item.content !== content || (item.image || "") !== image)
            if (job.target.action === "react") choices.unshift({content, image})
        }
        const first = choices[0]
        return {ownReaction: !!first, ownEmoji: first?.content, ownEmojiImage: first?.image}
    }
    ActionTasks {
        id: tasks
        owner: self.pubkey
        bridge: self.bridge
        onNotice: (message, warning, details) => self.actionNotice(message, warning, details)
        onVoted: event => self.published(event)
        onPayments: history => self.history = history
        onZapConfirmed: id => self.zapConfirmed(id)
    }
    property string deletionPreview: ""
    property string deletionId: ""
    Connections {
        target: postDeletion
        function onNotice(message, warning) {
            if (!warning) { self.actionNotice(message, false, ""); return }
            const text = qsTr("Delete %1").arg(self.deletionPreview) + ": " + message
            self.actionNotice(text, true, text + "\n\nEvent: " + self.deletionId + "\nAuthor: " + self.pubkey)
        }
        function onPublished(event) {
            if (event.pubkey === self.pubkey) self.published(event)
        }
    }
    property string awaitingDelivery: ""
    property bool preparingQr: false
    property bool manualLogin: false
    readonly property bool qrLogin: mode === "login" && !manualLogin
    function showQr() {
        if (busy || code) return
        manualLogin = false
        secret.clear()
        send("qr")
    }
    function stopPairing() {
        if ((code || busy) && bridge) bridge.send({action: "cancel"})
        awaitingBridge = false
        preparingQr = false
        code = ""
    }
    function useLink() {
        stopPairing()
        manualLogin = true
        message = ""
        secret.forceActiveFocus()
    }
    property string emoji: "🧡"
    property string emojiImage: ""
    property var suggestions: []
    readonly property bool social: ["react", "repost", "undoRepost"].includes(mode)
    readonly property var matchingIds: (row.ownChoices || []).find(item =>
        item.content === emoji && (item.image || "") === emojiImage)?.ids || []
    readonly property bool undoReaction: mode === "react" && matchingIds.length > 0
    readonly property bool removing: undoReaction || mode === "undoRepost"
    readonly property bool writing: mode === "reply" || mode === "compose"
    readonly property color ink: theme.light ? "#293945" : "#e5edf2"
    readonly property color blue: theme.light ? "#2479a9" : "#79c4f2"
    readonly property bool managing: mode === "editList" || mode === "unlockList"
    property bool createList: false
    property string snapshot: ""
    function listVersion() {
        const known = backend.profile.lists || {}
        return Object.keys(known).sort().map(k => known[k].id).join(",")
    }
    function editList(kind, tag, target, add, label) {
        createList = false
        open("editList", {kind: kind, tag: tag, target: target, add: add, label: label})
    }
    function unlockList(event) { open("unlockList", event) }
    function listTitle() {
        if (mode === "unlockList") return row.kind === 10015 ? qsTr("Unlock private hashtags?") : qsTr("Unlock private mutes?")
        if (createList) return qsTr("Create a hashtag list?")
        return row.add ? qsTr("Follow %1?").arg(row.label) : qsTr("Unfollow %1?").arg(row.label)
    }
    function listExplanation() {
        if (mode === "unlockList") return row.kind === 10015
            ? (remembered
                ? qsTr("Your signer decrypts the list. Feather saves the hashtag names in your desktop keyring until you sign out. Relays can see which tags you request.")
                : qsTr("Your signer decrypts the list for this session. Relays will see the hashtags Feather requests."))
            : qsTr("Your signer decrypts the mute list. Feather keeps the private entries in memory until you sign out.")
        if (createList) return qsTr("No existing list was found. Create a new public list with %1 as its first entry?").arg(row.label)
        return row.add ? qsTr("This hashtag will be public and posts with this tag will appear on Home.") : qsTr("Remove this hashtag from your list.")
    }
    Connections {
        target: backend
        function onQueued(id, saved) {
            if (!self.awaitingDelivery || id !== self.awaitingDelivery) return
            self.awaitingDelivery = ""
            self.awaitingBridge = false
            if (!saved) {
                self.message = self.writing
                    ? qsTr("Couldn’t save to the delivery queue. Your draft is still here.")
                    : qsTr("Couldn’t save to the delivery queue.")
                return
            }
            if (self.writing) {
                if (editor.mirrorWarning) self.actionNotice(editor.mirrorWarning, true, editor.failedServers.join("\n"))
                editor.finish(true)
            }
            self.mode = "done"
            sheet.close()
        }
        function onChanged() {
            self.restoreInterests()
            if (self.busy && self.mode === "editList" && self.snapshot !== self.listVersion()) {
                self.snapshot = self.listVersion()
                self.bridge.send({action: "listSnapshot", value: backend.profile.lists || {}})
            }
        }
    }
    signal published(var event)

    readonly property string queueError: qsTr("Can’t open the delivery queue. Check for another running copy of Feather or a storage error.")

    // A quick action must never borrow the last sheet's target or emoji.
    // Both paths use the same signer queue and durable delivery journal.
    function submitSocial(target, action, content = "", image = "", ids = []) {
        if (!pubkey || !bridge || busy || !target?.id || target.original?.id !== target.id) return false
        if (backend.profile.deliveryUnavailable) {
            actionNotice(queueError, true, "")
            return false
        }
        const reaction = action === "react" || action === "undoReaction"
        if (action === "undoReaction" && !ids.length) return false
        const request = {action, durable: true, proofOfWork, remember: remembered,
            outbox: backend.profile.outbox || [], value: action === "react" ? content : "",
            row: {id: target.id, author: target.author, kind: target.kind, original: target.original,
                hint: target.hints?.[0] || "", emojiImage: action === "react" ? image : undefined,
                ownReaction: ids[0] || "", ownReactionIds: action === "undoReaction" ? ids : undefined,
                ownRepost: target.ownRepost || "", ownRepostKind: target.ownRepostKind || 0,
                ownRepostIds: action === "undoRepost" ? target.ownRepostIds : undefined}}
        if (!tasks.submit(request, JSON.stringify([content, image]), target, 0)) return false
        if (!reaction) repostChanged(target.id)
        else if (action === "react") reactionAdded(target.id)
        return true
    }
    function quickReaction(target) {
        if (active || !target?.id || pending("reaction", target.id)) return
        if (!target.ownReaction) submitSocial(target, "react", "🧡")
        else {
            const choice = previousReaction(target)
            submitSocial(target, "undoReaction", choice.content, choice.image, target.ownReactionIds)
        }
    }
    function quickRepost(target) {
        if (active || !target?.id || pending("repost", target.id)) return
        submitSocial(target, target.ownRepost ? "undoRepost" : "repost")
    }
    function uploadDraft(files) {
        if (!bridge || bridge.preview || busy || !writing || !editor.canUpload || editor.account !== pubkey) return
        editor.beginUpload(files)
        message = ""
        uploadingDraft = true
        awaitingBridge = true
        bridge.send({action: "uploadDraft", owner: editor.account, picture: editor.picture,
                     preferredServer, attachments: files, remaining: 8000 - editor.text.replace(/\s+$/, "").length, outbox: backend.profile.outbox || []})
    }
    function send(action, value = "") {
        if (!bridge || busy) return
        if (backend.profile.deliveryUnavailable && (action === "compose" || action === "reply")) {
            message = queueError
            return
        }
        preparingQr = action === "qr"
        if (writing) editor.beginUpload()
        message = ""
        const request = {action: action, durable: true, proofOfWork: proofOfWork, remember: pubkey ? remembered : remember.checked, value: value, outbox: backend.profile.outbox || [],
            preferredServer: writing ? preferredServer : undefined,
            gifs: writing ? editor.gifs : [],
            attachments: writing ? editor.attachments : [], picture: writing && editor.picture,
            choices: action === "vote" ? value : [],
            row: {id: row.id || "", root: row.root || "", address: row.address || "", rootAddress: row.rootAddress || "",
            hint: row.hints?.[0] || "", rootHint: row.rootHint || "",
            original: action === "reviewZap" ? row.original : undefined,
            poll: action === "vote" ? Object.assign({}, row.poll, {ballots: []}) : undefined,
            rootAuthor: row.rootAuthor || "", rootKind: row.rootKind || "",
            rootType: row.rootType, rootIdentifier: row.rootIdentifier, participants: row.participants,
            author: row.author || "", kind: row.kind || 1, lud06: row.lud06 || "", lud16: row.lud16 || ""}}
        if (action === "zap" || action === "vote") {
            if (tasks.submit(request, "", row, picker.sats)) {
                mode = "done"
                sheet.close()
            }
            return
        }
        awaitingBridge = true
        bridge.send(request)
    }
    signal draftOpened(string target)
    signal draftClosed(var draft)
    function open(action, target = {}, selected = "", draftId = "", person = {}, reference = "") {
        if (busy) return
        finish.stop()
        review = ({})
        if (action === "zap") picker.reset()
        mode = action
        row = target
        message = ""
        code = ""
        secret.clear()
        if (writing) editor.openDraft(pubkey, row.id || draftId || (backend.mode === "photos" ? "picture" : "compose"), selected, person, reference)
        if (writing) draftOpened(editor.target)
        sheet.open()
        if (mode === "login") showQr()
        else if (mode === "wallet") secret.forceActiveFocus()
    }
    function showAccount() { if (pubkey) viewSettings(); else open("login") }
    signal requestMute(var person)
    function report(person) {
        if (!sheet.visible && (!busy || reports.busy)) reports.show(person)
    }
    ReportSheet {
        id: reports
        owner: self.pubkey
        bridge: self.bridge
        onRequestMute: person => self.requestMute(person)
        onFailed: (message, diagnostic) => self.actionNotice(message, true, diagnostic)
    }
    function logout() { open("logout"); send("logout") }
    function showWallet() { open(wallet ? "balance" : "wallet") }
    function canQuickZap(target) {
        return !!quickGrant && wallet && !!target?.id && target.original?.id === target.id
            && target.author !== pubkey && !target.zapped && !history.unavailable
            && !history.paid?.includes(target.id) && !history.pending?.some(item => item.note === target.id)
            && target.original.tags != null && !Array.prototype.some.call(target.original.tags, tag => tag[0] === "zap" && tag[1] === pubkey)
    }
    function tapZap(target, sats = "21") {
        if (active || busy || !target?.id || pending("zap", target.id)) return
        if (!canQuickZap(target)) {
            const reason = !wallet ? qsTr("Press W to connect a wallet.")
                : history.unavailable ? qsTr("Can't read the local payment history. Zaps are paused.")
                : history.pending?.some(item => item.note === target.id) ? qsTr("Still unconfirmed. Check your wallet.")
                : qsTr("Press Shift+Z to review this zap.")
            actionNotice(reason, true, "")
            return
        }
        if (!bridge || bridge.preview) return
        const request = {action: "zap", quickGrant, quickSats: sats, outbox: backend.profile.outbox || [],
            row: {id: target.id, author: target.author, kind: target.kind,
                  address: target.address || "", original: target.original}}
        tasks.submit(request, "", target, sats)
    }
    function zap(target, amount = "21", compose = false) {
        if (busy) return
        if (pending("zap", target.id)) { actionNotice(qsTr("Zap in progress."), false, ""); return }
        open(wallet ? "zap" : "wallet", target)
        if (!wallet) return
        if (compose) picker.writeMessage()
        else picker.selectAmount(amount)
    }
    function zapMenu(target, button) {
        if (busy || active || !pubkey || !target?.id) return
        if (!wallet || pending("zap", target.id)) { zap(target); return }
        zapChoices.post = target
        zapChoices.owner = pubkey
        zapChoices.grant = quickGrant
        showMenu(zapChoices, button)
    }
    function reply(target, selected = "") { open("reply", target, selected) }
    function sendPoll(target, choices) {
        if (active || busy || pending("vote", target.id)) return
        mode = "vote"
        row = target
        send("vote", choices)
        row = ({})
    }
    readonly property bool editing: sheet.visible && writing
    readonly property bool acceptingFiles: editing && !closingDraft && !editor.cancelling
    function pasteImage(image, upload) {
        if (!pubkey || closingDraft || (busy && !uploadingDraft)) return
        if (!editing) open("compose", {}, "", "compose")
        if (editor.account === pubkey) editor.pasteImage(image, upload)
    }
    function attach(files, upload = false) {
        if (!pubkey || (busy && !(editing && uploadingDraft && editor.account === pubkey))) return
        if (!editing) open("compose", {}, "", "compose")
        editor.receive(files, upload)
    }
    function quote(target) {
        if (!pubkey || busy || active || !target?.id) return
        const reference = backend.reference(target)
        if (reference) open("compose", {}, "", "compose", {}, reference)
    }
    function compose(pick = false, person = null) {
        if (!pubkey || busy || active) return
        open("compose", {}, "", "", person)
        if (pick) editor.pickWhenReady = true
    }
    function chooseReaction(choice) {
        custom.clear()
        emoji = choice.content
        emojiImage = choice.image || ""
        message = ""
    }
    function previousReaction(target) {
        return {content: target.ownEmoji || "+", image: target.ownEmojiImage || ""}
    }
    function showEmojiPicker() {
        if (busy || !sheet.visible || mode !== "react" || self.pickingEmoji) return
        fullPicker.active = true
        fullPicker.picker?.show(backend.profile.customReactions || [], backend.profile.recentReactions || [],
                         row.ownChoices || [], {content: emoji, image: emojiImage})
    }
    function reactionOptions(target) {
        // Keep choices stable during review, even if a new event arrives.
        const sent = target.ownChoices || []
        const options = sent.concat(backend.profile.suggestions || [], backend.profile.recentReactions || [])
        const choices = options.filter((choice, index) => options.findIndex(item =>
            item.content === choice.content && item.image === choice.image) === index)
        return choices.slice(0, 6)
    }
    function reactionMenu(target, button) {
        if (busy || active || !pubkey || !target?.id) return
        reactions.owner = pubkey
        reactions.post = target
        reactions.options = reactionOptions(target)
        showMenu(reactions, button)
    }
    function showMenu(menu, button) {
        const point = button?.visible ? button.mapToItem(menu.parent, button.width / 2, 0) : null
        menu.x = point ? point.x - menu.width / 2 : (menu.parent.width - menu.width) / 2
        menu.y = point ? (point.y > menu.height + 12 ? point.y - menu.height - 4
            : point.y + button.height + 4) : menu.parent.height - menu.height - 24
        menu.open()
    }
    function react(target, full = false) {
        if (busy || active) return
        suggestions = reactionOptions(target)
        chooseReaction(target.ownReaction ? previousReaction(target) : {content: "🧡"})
        open("react", target)
        if (full) Qt.callLater(showEmojiPicker)
    }
    function repost(target) { open(target.ownRepost ? "undoRepost" : "repost", target) }
    function removePost(target) {
        if (active || busy || !pubkey || !target?.original || target.author !== pubkey ||
                target.original.id !== target.id || target.original.pubkey !== pubkey ||
                target.original.kind !== target.kind || ![1, 20, 1111].includes(target.kind)) return
        deletionId = target.id
        const snippet = NoticeContext.preview(target.original.content)
        deletionPreview = snippet ? "“" + snippet + "”" : NoticeContext.shortKey(target.id)
        postDeletion.request(target.original, [...(backend.profile.writeRelays || []), ...(target.relays || [])])
    }
    function submit() {
        if (busy) return
        if (mode === "editList") {
            snapshot = listVersion()
            send(mode, {kind: row.kind, tag: row.tag, target: row.target, add: row.add,
                        allowCreate: createList, known: backend.profile.lists || {}})
        } else if (mode === "unlockList") send(mode, row)
        else if (writing && editor.canSend) send(mode, editor.text)
        else if (social) {
            const action = undoReaction ? "undoReaction" : mode
            if (action === "react" && !emoji) return
            if (submitSocial(row, action, emoji, emojiImage, matchingIds)) {
                mode = "done"
                sheet.close()
            }
        } else if (mode === "zap" && picker.valid) send("reviewZap", {sats: picker.sats, comment: picker.comment})
        else if (mode === "review" && review.token) send("zap", review.token)
        else if ((mode === "login" || mode === "wallet") && secret.text.trim()) {
            send(mode, secret.text.trim())
            secret.clear()
        }
    }

    Connections {
        target: self.bridge
        ignoreUnknownSignals: true
        function onResult(data) {
            if (data.splitPreview || data.walletInfo || data.actionResult || data.listEdit || data.uploadServers || data.settings || data.report || data.issue || data.deletion) return
            if (data.delivery) {
                if (!self.busy || !self.writing || self.pubkey !== data.delivery.pubkey) return
                self.awaitingDelivery = data.delivery.id
                backend.enqueue(data.delivery, self.row.original || {})
                return
            }
            if (data.pubkey !== undefined) self.awaitingDelivery = ""
            if (data.progress) {
                if (self.writing) editor.updateUpload(data.progress)
                return
            }
            if (data.image && !self.preparingQr) return
            self.preparingQr = false
            self.awaitingBridge = false
            const wasUploading = self.uploadingDraft
            self.uploadingDraft = false
            if (self.writing && wasUploading) editor.uploadComplete(!!data.uploaded, !!data.attachmentFailed && !self.closingDraft)
            if (wasUploading && self.closingDraft) {
                self.closingDraft = false
                if (data.pubkey === undefined && editor.canSave && !editor.composing) {
                    sheet.close()
                    return
                }
            }
            if (data.uploaded) return
            if (data.missing) {
                if (!self.row.add) self.message = qsTr("No list found. Nothing was changed.")
                else self.createList = true
                return
            }
            if (data.image) { self.code = data.image; return }
            self.code = ""
            if (data.history) self.history = data.history
            if (data.review) {
                self.review = data.review
                self.mode = "review"
                return
            }
            if (data.checked !== undefined) {
                self.message = data.checked ? qsTr("Payment confirmed.") : qsTr("Still unconfirmed. Check your wallet.")
                return
            }
            if (data.error) {
                if (self.mode === "zap" && self.row.id && data.pubkey === undefined) {
                    tasks.failure(tasks.context("reviewZap", self.row, picker.sats), data.error, data.zapFailure)
                    return
                }
                if (self.mode === "review") { self.review = ({}); self.mode = "zap" }
                if (self.writing && data.pubkey !== undefined) editor.finish(false)
                if (data.pubkey !== undefined) { self.pubkey = data.pubkey; self.wallet = false; self.mode = "login" }
                const reconnect = self.resuming && data.pubkey === undefined
                self.resuming = false
                if (reconnect) { self.open("login"); return }
                self.message = data.error
                if (!sheet.visible) sheet.open()
                return
            }
            if (data.remembered !== undefined) self.remembered = data.remembered
            if (data.pubkey !== undefined) {
                self.interests = data.interests || null
                self.pubkey = data.pubkey
                self.restoreInterests()
            }
            if (data.wallet !== undefined) {
                self.quickGrant = data.quickGrant || ""
                self.wallet = data.wallet
            }
            if (self.resuming) {
                self.resuming = false
                if (data.sent) self.actionNotice(data.sent, true, "")
                return
            }
            if (self.mode === "wallet" && data.wallet) {
                if (self.row.id) self.zap(self.row)
                else self.showWallet()
                return
            }
            if (self.writing && data.sent) editor.finish(true)
            if (data.temporary) {
                self.mode = "done"
                self.message = qsTr("Keyring unavailable. Connected for this session.")
                return
            }
            if (data.sent) {
                if (data.event) self.published(data.event)
                if (data.unlocked && data.privateTags) backend.unlock(data.unlocked, data.privateTags)
                self.mode = "done"
                self.message = data.sent
                finish.restart()
            } else sheet.close()
        }
    }
    Timer { id: finish; interval: 1200; onTriggered: if (self.mode === "done") sheet.close() }

    Shortcut {
        sequences: ["Ctrl+Return", "Ctrl+Enter"]
        enabled: sheet.visible && !self.pickingEmoji && (self.social || self.managing || self.mode === "zap") && !self.busy
        onActivated: self.submit()
    }

    WalletScanner {
        id: qrScanner
        available: sheet.visible && self.mode === "wallet" && !!self.pubkey && !self.busy
        preview: !!self.bridge?.preview
        onWarning: message => {
            if (message) secret.clear()
            self.message = message
        }
        onFilled: link => {
            self.message = qsTr("Wallet link ready. Press Enter to connect.")
            secret.text = link
            secret.forceActiveFocus()
        }
    }

    readonly property bool pickingEmoji: !!fullPicker.picker?.visible
    Loader {
        id: fullPicker
        active: false
        readonly property EmojiPicker picker: item as EmojiPicker
        sourceComponent: EmojiPicker {
            onChosen: choice => self.chooseReaction(choice)
            onClosed: Qt.callLater(fullPicker.unload)
        }
        function unload() {
            if (!self.pickingEmoji) active = false
        }
    }
    Shortcut {
        sequence: "Ctrl+F"
        enabled: sheet.visible && self.mode === "react" && !self.busy && !self.pickingEmoji
        onActivated: self.showEmojiPicker()
    }

    component ReactionButton: ToolButton {
        id: choice
        required property var modelData
        property bool compact: false
        readonly property bool selected: !compact && self.emoji === modelData.content && self.emojiImage === (modelData.image || "")
        function pick() {
            if (compact) reactions.pick(modelData)
            else self.chooseReaction(modelData)
        }
        implicitWidth: 46
        implicitHeight: 46
        padding: 5
        Accessible.name: modelData.content
        Accessible.checkable: true
        Accessible.checked: selected
        ToolTip.visible: hovered || visualFocus
        ToolTip.text: modelData.ids ? qsTr("Remove %1").arg(modelData.content) : modelData.content
        Label {
            visible: !!choice.modelData.ids
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            color: self.blue
            text: "✓"
        }
        Keys.onReturnPressed: pick()
        Keys.onEnterPressed: pick()
        contentItem: Item {
            RemoteImage {
                id: picture
                anchors.centerIn: parent
                width: Math.min(30, parent.width)
                height: width
                sourceSize: Qt.size(80, 80)
                fillMode: Image.PreserveAspectFit
                requestUrl: choice.modelData.image ? backend.imageSource(choice.modelData.image) : ""
            }
            Text {
                anchors.fill: parent
                visible: !choice.modelData.image || picture.status === Image.Error
                    || (picture.status === Image.Ready && picture.implicitWidth < 2)
                text: choice.modelData.content === "+" ? "♥" : choice.modelData.content === "-" ? "−" : choice.modelData.content
                textFormat: Text.PlainText
                font.pixelSize: choice.modelData.image ? 12 : 24
                color: self.ink
                elide: Text.ElideRight
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
        }
        background: Rectangle {
            anchors.centerIn: parent
            width: Math.min(choice.width, choice.height)
            height: width
            radius: width / 2
            color: self.blue
            opacity: choice.selected ? 0.3 : choice.hovered || choice.visualFocus ? 0.12 : 0
        }
        onClicked: pick()
    }

    Popup {
        id: zapChoices
        parent: Overlay.overlay
        property string owner: ""
        property string grant: ""
        property var post: ({})
        property var choice: null
        modal: true
        focus: true
        margins: 8
        padding: 6
        width: Math.min(300, parent.width - 16)
        background: Rectangle { radius: 20; color: theme.light ? "#f5fafd" : "#18232b" }
        Overlay.modal: Rectangle { color: "#33000000" }
        contentItem: ColumnLayout {
            ZapSplitRow {
                id: quickSplit
                Layout.fillWidth: true
                bridge: self.bridge
                owner: zapChoices.owner
                note: zapChoices.post
                tint: quickGrid.blue
                muted: theme.light ? "#647582" : "#a8bac6"
                onReturnToAmount: quickGrid.forceActiveFocus()
                onProfile: key => {
                    zapChoices.close()
                    self.viewRecipient(key)
                }
            }
            ZapChoices {
                id: quickGrid
                Layout.fillWidth: true
                enabled: quickSplit.valid
                onPicked: (value, compose) => {
                    if (!zapChoices.visible || zapChoices.choice || !quickSplit.valid) return
                    zapChoices.choice = {value, compose}
                    zapChoices.close()
                }
            }
        }
        onClosed: {
            const target = post
            const selected = choice
            post = ({})
            choice = null
            if (!selected || !target.id || owner !== self.pubkey || grant !== self.quickGrant || !self.wallet) return
            if (selected.value && self.canQuickZap(target)) self.tapZap(target, selected.value)
            else self.zap(target, selected.value, selected.compose)
        }
    }
    Popup {
        id: reactions
        parent: Overlay.overlay
        property string owner: ""
        property bool searching: false
        property var post: ({})
        property var options: []
        modal: true
        focus: true
        margins: 8
        padding: 6
        width: Math.min(348, parent.width - 16)
        height: 60
        background: Rectangle { radius: 20; color: theme.light ? "#f5fafd" : "#18232b" }
        Overlay.modal: Rectangle { color: "#33000000" }
        function pick(choice) {
            if (!visible || searching || !post.id || !choice || owner !== self.pubkey) return
            const target = post
            post = ({})
            close()
            self.submitSocial(target, choice.ids?.length ? "undoReaction" : "react",
                              choice.content, choice.image || "", choice.ids || [])
        }
        function more() {
            searching = true
            close()
        }
        onClosed: {
            const target = post
            post = ({})
            options = []
            if (searching && target.id && owner === self.pubkey) self.react(target, true)
            searching = false
        }
        contentItem: RowLayout {
            spacing: 0
            Repeater {
                model: reactions.options
                ReactionButton {
                    id: option
                    required property int index
                    compact: true
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    Layout.preferredWidth: 48
                    Shortcut {
                        sequence: String(option.index + 1)
                        autoRepeat: false
                        enabled: reactions.visible
                        onActivated: option.pick()
                    }
                }
            }
            ToolButton {
                Layout.fillWidth: true
                Layout.preferredWidth: 48
                Layout.minimumWidth: 0
                icon.source: "qrc:/icons/plus.svg"
                icon.color: self.blue
                Accessible.name: qsTr("Search emoji")
                onClicked: reactions.more()
                Shortcut { sequence: "Ctrl+F"; enabled: reactions.visible; onActivated: reactions.more() }
            }
        }
    }

    Popup {
        id: sheet
        parent: Overlay.overlay
        readonly property bool standalone: self.mode === "compose"
        readonly property bool reply: self.mode === "reply"
        x: parent ? (parent.width - width) / 2 : 0
        y: parent ? (reply ? parent.height - height : (parent.height - height) / 2) : 0
        width: standalone ? (parent?.width || 640) : reply ? Math.min(640, parent?.width || 640)
            : Math.min(456, parent ? parent.width - 24 : 456)
        readonly property int replyHeight: 388 + (editor.media.length ? 124 : 0)
        readonly property bool shortReply: reply && !!parent && parent.height - 24 < replyHeight
        readonly property bool compactReaction: self.mode === "react" && !!parent && parent.height < 450
        height: standalone ? (parent?.height || 580)
            : Math.min(reply ? replyHeight : body.implicitHeight + padding * 2, parent ? parent.height - 24 : 580)
        horizontalPadding: standalone ? Math.max(24, (width - 704) / 2) : reply ? 24 : padding
        modal: true
        Overlay.modal: Rectangle { color: "#85000000" }
        focus: true
        padding: compactReaction || shortReply ? 12 : reply ? 24 : 22
        closePolicy: self.pickingEmoji || editor.pickingGif || editor.previewing || qrScanner.scanning ? Popup.NoAutoClose : self.busy ? (self.mode === "login" ? Popup.CloseOnEscape : Popup.NoAutoClose)
                               : Popup.CloseOnEscape | Popup.CloseOnPressOutside
        onAboutToHide: if (self.writing) editor.cancelling = true
        onClosed: {
            qrScanner.stop()
            if (self.mode === "login") self.stopPairing()
            self.manualLogin = false
            self.suggestions = []
            if (self.pickingEmoji) fullPicker.picker.close()
            self.emojiImage = ""
            if (self.writing && editor.canSave && editor.account === self.pubkey
                && (editor.text || editor.media.length)) {
                const row = self.row
                self.draftClosed({mode: self.mode, target: editor.target, row: {
                    id: row.id, name: row.name, root: row.root, address: row.address, rootAddress: row.rootAddress,
                    rootType: row.rootType, rootIdentifier: row.rootIdentifier, participants: row.participants,
                    hints: row.hints, rootHint: row.rootHint, rootAuthor: row.rootAuthor, rootKind: row.rootKind,
                    replyIcon: row.replyIcon, replyExcerpt: NoticeContext.preview(row.replyExcerpt),
                    text: NoticeContext.preview(row.title || row.text), author: row.author, kind: row.kind}})
            }
            if (!self.busy) self.row = ({})
            self.review = ({})
            picker.reset()
            secret.clear()
            if (self.writing) editor.finish(false)
        }
        Material.accent: self.blue
        Material.foreground: self.ink
        background: Rectangle {
            radius: sheet.standalone ? 0 : 22
            bottomLeftRadius: sheet.reply ? 0 : radius
            bottomRightRadius: sheet.reply ? 0 : radius
            color: self.writing ? editor.surface : theme.light ? "#f5fafd" : "#18232b"
        }
        contentItem: ColumnLayout {
            id: body
            Shortcut {
                sequences: ["Ctrl+Return", "Ctrl+Enter"]
                enabled: sheet.visible && self.mode === "login" && !self.busy && !self.code
                onActivated: self.showQr()
            }
            Shortcut {
                sequence: "Ctrl+L"
                enabled: sheet.visible && self.qrLogin
                onActivated: self.useLink()
            }

            spacing: sheet.compactReaction || sheet.shortReply ? 5 : 12
            Shortcut {
                sequence: "Ctrl+W"
                autoRepeat: false
                enabled: sheet.visible && closeDraftButton.visible && closeDraftButton.enabled
                    && editor.canSave && !editor.composing
                    && !editor.previewing && !editor.pickingGif
                onActivated: self.closeDraft()
            }
            RowLayout {
                visible: self.writing
                Layout.fillWidth: true
                ToolButton {
                    id: closeDraftButton
                    enabled: !self.busy || (self.uploadingDraft && !self.closingDraft
                        && editor.canSave && !editor.composing)
                    icon.source: "qrc:/icons/close.svg"
                    icon.color: self.ink
                    Accessible.name: qsTr("Close and keep draft")
                    ToolTip.visible: hovered || visualFocus
                    ToolTip.text: Accessible.name + "  Ctrl+W"
                    onClicked: self.closeDraft()
                }
                Item { Layout.fillWidth: true }
                Avatar {
                    Layout.preferredWidth: 40
                    Layout.preferredHeight: 40
                    person: backend.profile.self || ({})
                    Accessible.name: qsTr("Posting as %1").arg(person.name || NoticeContext.shortKey(self.pubkey))
                    ToolTip.visible: authorHover.hovered
                    ToolTip.text: Accessible.name
                    HoverHandler { id: authorHover }
                }
            }
            ReplyContext {
                Layout.fillWidth: true
                visible: sheet.reply
                textSize: 12
                authorName: self.row.name || NoticeContext.shortKey(self.row.author)
                excerpt: self.row.replyExcerpt ?? NoticeContext.preview(self.row.title || self.row.text)
                glyph: self.row.replyIcon || "reply"
                accent: self.blue
                muted: theme.light ? "#647582" : "#a8bac6"
            }
            Label {
                Layout.fillWidth: true
                textFormat: Text.PlainText
                font.pixelSize: 18
                color: self.ink
                elide: Text.ElideRight
                horizontalAlignment: self.qrLogin ? Text.AlignHCenter : Text.AlignLeft
                text: self.qrLogin && (self.code || self.preparingQr) ? qsTr("Scan with your signer")
                    : self.mode === "login" ? qsTr("Connect your signer")
                    : self.managing ? self.listTitle()
                    : self.mode === "balance" ? qsTr("Wallet")
                    : self.mode === "review" ? qsTr("Review zap")
                    : self.mode === "wallet" ? qsTr("Nostr Wallet Connect")
                    : self.mode === "logout" ? qsTr("Log out")
                    : self.writing ? ""
                    : self.mode === "vote" ? qsTr("Vote")
                    : self.undoReaction ? qsTr("Remove your %1 reaction?").arg(self.emoji)
                    : self.mode === "react" ? qsTr("React to %1").arg(self.row.name || "")
                    : self.mode === "repost" ? qsTr("Repost from %1?").arg(self.row.name || "")
                    : self.mode === "undoRepost" ? qsTr("Undo your repost?")
                    : self.mode === "zap" ? picker.splitTitle || qsTr("Zap %1").arg(self.row.name || "") : ""
                visible: text.length > 0
            }
            Label {
                Layout.fillWidth: true
                textFormat: Text.PlainText
                text: self.row.text || self.row.title || self.row.photo || ""
                visible: text.length > 0 && self.social && !(sheet.compactReaction && sheet.parent.height < 370)
                wrapMode: Text.Wrap
                maximumLineCount: 2
                elide: Text.ElideRight
                color: self.ink
                opacity: 0.75
            }
            Label {
                Layout.fillWidth: true
                visible: self.removing
                text: qsTr("Feather will ask relays to delete it. Copies may remain elsewhere.")
                color: self.ink
                wrapMode: Text.Wrap
            }
            RowLayout {
                Layout.fillWidth: true
                visible: self.mode === "react" && !self.busy
                spacing: 2
                Repeater {
                    model: self.suggestions
                    ReactionButton {
                        id: suggestion
                        required property int index
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        Layout.preferredWidth: 46
                        Shortcut {
                            sequence: "Alt+" + (suggestion.index + 1)
                            enabled: sheet.visible && self.mode === "react" && !self.busy && !self.pickingEmoji
                            onActivated: self.chooseReaction(suggestion.modelData)
                        }
                    }
                }
                ToolButton {
                    Layout.preferredWidth: 42
                    Layout.minimumWidth: 32
                    icon.source: "qrc:/icons/plus.svg"
                    icon.color: self.blue
                    Accessible.name: qsTr("Search emoji")
                    ToolTip.visible: hovered || visualFocus
                    ToolTip.text: qsTr("Search emoji") + " · Ctrl+F"
                    onClicked: self.showEmojiPicker()
                }
            }
            Label {
                visible: self.mode === "react" && !self.busy && !!self.emojiImage
                Layout.fillWidth: true
                text: self.emoji + "  " + self.emojiImage
                textFormat: Text.PlainText
                elide: Text.ElideMiddle
                color: self.ink
                opacity: 0.75
            }
            RowLayout {
                Layout.fillWidth: true
                visible: self.mode === "react" && !self.busy
                OwnReaction {
                    Layout.preferredWidth: 36
                    Layout.preferredHeight: 28
                    note: ({ownReaction: !!self.emoji, ownEmoji: self.emoji, ownEmojiImage: self.emojiImage})
                }
                TextField {
                    id: custom
                    Layout.fillWidth: true
                    maximumLength: 64
                    placeholderText: qsTr("Paste another emoji")
                    onTextEdited: {
                        self.emojiImage = ""
                        self.emoji = text.trim()
                        self.message = ""
                    }
                }
                Button {
                    visible: !!self.row.ownReaction && !self.undoReaction
                    text: qsTr("Undo reaction")
                    onClicked: self.chooseReaction(self.previousReaction(self.row))
                }
            }
            Item {
                Layout.alignment: Qt.AlignHCenter
                Layout.preferredHeight: Math.min(336, sheet.parent ? sheet.parent.height - 184 : 336, body.width)
                Layout.preferredWidth: Layout.preferredHeight
                visible: self.qrLogin && (self.preparingQr || !!self.code)
                Plume {
                    anchors.centerIn: parent
                    visible: self.preparingQr
                    width: parent.width * 0.44
                    SequentialAnimation on rotation {
                        running: self.preparingQr && Application.styleHints.accessibility?.motionPreference !== Qt.ReducedMotion
                        loops: Animation.Infinite
                        NumberAnimation { to: 9; duration: 950; easing.type: Easing.InOutSine }
                        NumberAnimation { to: -9; duration: 1100; easing.type: Easing.InOutSine }
                    }
                }
                Image {
                    anchors.fill: parent
                    source: self.code
                    smooth: false
                    cache: false
                    Accessible.name: qsTr("Scan with your signer")
                }
            }
            TextField {
                id: secret
                Layout.fillWidth: true
                visible: (self.mode === "login" && self.manualLogin) || self.mode === "wallet"
                placeholderText: self.mode === "login" ? qsTr("Signer link") : "nostr+walletconnect://"
                echoMode: TextInput.Password
                onTextEdited: if (self.mode === "wallet") self.message = ""
                inputMethodHints: Qt.ImhHiddenText | Qt.ImhSensitiveData | Qt.ImhNoPredictiveText
                enabled: !self.busy && !qrScanner.scanning
                onAccepted: self.submit()
            }
            RowLayout {
                Layout.fillWidth: true
                visible: self.mode === "login"
                spacing: 0
                CheckBox {
                    id: remember
                    Layout.fillWidth: true
                    visible: !!self.bridge && self.bridge.canRemember
                    enabled: self.qrLogin || !self.busy
                    checked: !!self.bridge && self.bridge.canRemember
                    text: qsTr("Remember in desktop keyring")
                    onToggled: if (self.qrLogin && (self.preparingQr || self.code))
                        self.bridge.send({action: "rememberPairing", remember: checked})
                }
                Item { Layout.fillWidth: true; visible: !remember.visible }
                ToolButton {
                    visible: self.qrLogin
                    icon.source: "qrc:/icons/link.svg"
                    icon.color: self.blue
                    Accessible.name: qsTr("Use a signer link")
                    ToolTip.text: Accessible.name + " (Ctrl+L)"
                    ToolTip.visible: hovered || visualFocus
                    onClicked: self.useLink()
                }
                ToolButton {
                    icon.source: "qrc:/icons/settings.svg"
                    icon.color: self.blue
                    enabled: self.qrLogin || !self.busy
                    Accessible.name: qsTr("Settings")
                    ToolTip.text: Accessible.name
                    ToolTip.visible: hovered || visualFocus
                    onClicked: { sheet.close(); self.viewSettings() }
                }
            }
            Label {
                Layout.fillWidth: true
                visible: self.managing
                textFormat: Text.PlainText
                text: self.managing ? self.listExplanation() : ""
                wrapMode: Text.Wrap
                maximumLineCount: 6
                elide: Text.ElideRight
                color: self.ink
            }
            WalletPanel {
                Layout.fillWidth: true
                visible: self.mode === "balance"
                busy: self.busy
                pendingZaps: tasks.zaps
                history: self.history
                bridge: self.bridge
                owner: sheet.opened && self.mode === "balance" && self.wallet && self.Window.window?.active ? self.pubkey : ""
                onUpdated: history => self.history = history
                onRemove: self.send("remove")
                onCheck: hash => self.send("checkPayment", hash)
            }
            ZapPicker {
                id: picker
                Layout.fillWidth: true
                visible: self.mode === "zap"
                busy: self.busy
                amounts: self.history.amounts || []
                bridge: self.bridge
                owner: sheet.visible && self.mode === "zap" ? self.pubkey : ""
                note: self.row
                onProfile: key => {
                    sheet.close()
                    self.viewRecipient(key)
                }
            }
            ZapReview {
                Layout.fillWidth: true
                visible: self.mode === "review"
                plan: self.review
                comment: picker.comment
            }
            Composer {
                id: editor
                identityDetails: self.identityDetails
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: self.writing
                busy: self.busy
                ink: self.ink
                blue: self.blue
                uploadingDraft: self.uploadingDraft
                onUploadNow: files => self.uploadDraft(files)
                onPreviewNotice: message => self.actionNotice(message, false, "")
                onSubmit: self.submit()
                onWarning: message => self.message = message
                onCancelUpload: {
                    editor.cancelling = true
                    self.bridge.send({action: "cancelUpload"})
                }
            }
            BusyIndicator {
                Layout.alignment: Qt.AlignHCenter
                Layout.preferredWidth: 24
                Layout.preferredHeight: 24
                visible: running
                running: self.busy && !self.writing && !self.preparingQr && !self.resuming
                Accessible.name: self.mode === "editList" ? qsTr("Checking relays and requesting signer approval…")
                    : self.mode === "balance" ? qsTr("Checking wallet…")
                    : self.mode === "zap" ? qsTr("Checking recipients…")
                    : self.mode === "review" ? qsTr("Waiting for your signer and wallet…")
                    : qsTr("Waiting for approval…")
            }
            Label {
                Layout.fillWidth: true
                textFormat: Text.PlainText
                horizontalAlignment: self.qrLogin ? Text.AlignHCenter : Text.AlignLeft
                text: self.message
                visible: text.length > 0
                wrapMode: Text.Wrap
                color: self.ink
            }
            RowLayout {
                Layout.fillWidth: true
                visible: !self.writing && !self.busy && !self.code && self.mode !== "balance" && self.mode !== "done" && self.mode !== "vote"
                Button {
                    visible: self.mode === "login"
                    Layout.fillWidth: self.qrLogin
                    text: qsTr("Show QR code")
                    ToolTip.text: "Ctrl+Enter"
                    ToolTip.visible: hovered
                    onClicked: self.showQr()
                }
                ToolButton {
                    visible: self.mode === "wallet"
                    enabled: qrScanner.ready
                    icon.source: "qrc:/icons/qr-scan.svg"
                    icon.color: self.blue
                    Accessible.name: qsTr("Scan wallet QR code")
                    ToolTip.visible: hovered
                    ToolTip.text: Accessible.name + " (Ctrl+R)"
                    onClicked: qrScanner.startCamera()
                }
                ToolButton {
                    visible: self.mode === "wallet"
                    enabled: qrScanner.ready
                    icon.source: "qrc:/icons/photo.svg"
                    icon.color: self.blue
                    Accessible.name: qsTr("Open wallet QR image")
                    ToolTip.visible: hovered
                    ToolTip.text: Accessible.name + " (Ctrl+O)"
                    onClicked: qrScanner.chooseImage()
                }
                Button {
                    visible: self.mode === "review"
                    text: qsTr("Back")
                    onClicked: { self.mode = "zap"; self.review = ({}) }
                }
                Button {
                    visible: self.social || self.managing || self.mode === "zap"
                    text: qsTr("Cancel")
                    onClicked: sheet.close()
                }
                Item { Layout.fillWidth: true; visible: !self.qrLogin }
                Button {
                    highlighted: true
                    visible: !self.qrLogin
                    enabled: self.mode === "login" || self.mode === "wallet" ? !qrScanner.scanning && secret.text.trim().length > 0
                        : self.mode === "react" ? !!self.emoji
                        : self.mode === "review" ? !!self.review.token
                        : self.mode !== "zap" || picker.valid
                    text: self.mode === "login" || self.mode === "wallet" ? qsTr("Connect")
                        : self.mode === "logout" ? qsTr("Retry")
                        : self.mode === "unlockList" ? qsTr("Unlock")
                        : self.mode === "editList" ? (self.createList ? qsTr("Create list") : qsTr("Confirm"))
                        : self.mode === "undoRepost" ? qsTr("Undo repost")
                        : self.mode === "repost" ? qsTr("Repost")
                        : self.undoReaction ? qsTr("Remove reaction")
                        : self.mode === "react" ? qsTr("React")
                        : self.mode === "zap" ? qsTr("Review")
                        : self.mode === "review" ? qsTr("Zap %1 sats").arg(self.review.due || "") : qsTr("Send")
                    ToolTip.visible: self.social && hovered
                    ToolTip.text: "Ctrl+Enter"
                    onClicked: self.mode === "logout" ? self.send("logout") : self.submit()
                }
            }
        }
    }
}
