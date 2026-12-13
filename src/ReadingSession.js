.pragma library

// Keep only navigation data. Never serialize a delegate, a search string,
// or a thread's original URL (which may include private relay hints).
function privateText(value) {
    return /[\x00-\x1f\x7f]|nsec1|bunker:|nostr\+walletconnect:/i.test(value)
}

function anchor(value) {
    if (typeof value !== "string" || privateText(value)) return ""
    return /^(?:[a-f0-9]{64}(?:\/[0-9]{1,3}|:[a-f0-9]{64})?|earlier:[a-f0-9]{64}|#[^\s]{1,128})$/.test(value) ? value : ""
}

function position(entry, feeds, backend) {
    if (!entry || typeof entry.page !== "string" || typeof entry.arg !== "string") return null
    if (entry.page === "search") return {page: "lookup", arg: "", top: true}
    const page = entry.page
    const scoped = ["profile", "thread", "repository"].includes(page)
    if (!scoped && !feeds.includes(page)) return null
    // Restore the search page without saving a query. Notification filters
    // come from the account settings, including any changes from Android.
    const raw = ["lookup", "notifications", "saved"].includes(page) ? "" : entry.arg
    if (raw.length > 8192 || privateText(raw)) return null
    const arg = raw ? backend.savedTarget(page, raw) : ""
    if ((raw || scoped) && !arg) return null
    if (page === "profile" && !/^[a-f0-9]{64}$/.test(arg)) return null
    let expansion
    if (page === "thread" && entry.expansion) {
        const {ancestors, branches} = entry.expansion
        expansion = {
            ancestors: Number.isInteger(ancestors) ? Math.max(31, Math.min(255, ancestors)) : 31,
            branches: Array.isArray(branches) ? branches.slice(-64).filter(id =>
                typeof id === "string" && /^[a-f0-9]{64}$/.test(id)) : []
        }
    }
    // Only keep the position within an immutable event, never the media URL.
    const picture = entry.photo
    const photo = page === "thread" && typeof picture?.id === "string" && /^[a-f0-9]{64}$/.test(picture.id)
        && Number.isInteger(picture.index) && picture.index >= 0 && picture.index < 1024
        ? {id: picture.id, index: picture.index} : undefined
    return {page, arg, expansion, photo, id: anchor(entry.id), first: anchor(entry.first), pageStart: anchor(entry.pageStart), top: !!entry.top,
            offset: Number.isFinite(entry.offset) ? Math.max(-1000000, Math.min(1000000, entry.offset)) : 0,
            toolbar: Number.isFinite(entry.toolbar) ? Math.max(0, Math.min(1, entry.toolbar)) : 1,
            depth: Number.isInteger(entry.depth) ? Math.max(0, Math.min(1000, entry.depth)) : 0}
}

function column(source, feeds, backend) {
    const clean = (items, limit) => Array.isArray(items)
        ? items.slice(-limit).map(item => position(item, feeds, backend)).filter(Boolean) : []
    const history = clean(source.history, 24)
    const current = position(source.current, feeds, backend) || history.pop() || {page: "home", arg: ""}
    return {current, history, places: clean(source.places, 64), keyboard: !!source.keyboard}
}

function capture(win, owner, backend) {
    const feeds = win.selector.all.map(item => item[0]).concat("lookup")
    const columns = []
    for (let i = 0; i < win.columnFeeds.length; i++) {
        const lane = win.paneAt(i)
        if (!lane) return ""
        const current = lane.restore ? Object.assign({}, lane.restore, {page: lane.view.mode, arg: lane.view.target})
                                     : lane.position()
        columns.push(Object.assign({feed: win.columnFeeds[i]}, column({current, history: lane.history,
                      places: Object.values(lane.places), keyboard: lane.keyboard}, feeds, backend)))
    }
    const session = {version: 2, owner, columns, selected: win.columnIndex, first: win.order[win.firstColumn]}
    let value = JSON.stringify(session)
    if (value.length > 524288) {
        // Keep open columns and their positions ahead of old branch lists.
        for (const lane of columns)
            for (const entry of lane.history.concat(lane.places)) delete entry.expansion
        value = JSON.stringify(session)
    }
    return value.length <= 524288 ? value : ""
}

function restore(win, owner, backend, value) {
    if (typeof value !== "string" || !value || value.length > 524288) return
    let saved
    try { saved = JSON.parse(value) } catch (_) { return }
    if (![1, 2].includes(saved?.version) || saved.owner !== owner || !Array.isArray(saved.columns)
        || !saved.columns.length || saved.columns.length > win.selector.all.length || saved.columns.some(item => !item)) return
    const names = win.selector.all.map(item => item[0])
    const feeds = names.concat("lookup")
    // Older layouts allowed duplicate feeds. Keep the active copy, and
    // infer the parent feed of an open thread from its navigation history.
    const states = new Map([["home", null]])
    let selected = "home"
    saved.columns.forEach((item, i) => {
        const state = column(item, feeds, backend)
        const root = [state.current].concat(state.history.slice().reverse()).find(entry =>
            (names.includes(entry.page) || entry.page === "lookup") && !entry.arg)
        const name = names.includes(item.feed) ? item.feed : root?.page === "lookup" ? "search" : root?.page || "home"
        if (!states.get(name) || i === saved.selected) states.set(name, state)
        if (i === saved.selected) selected = name
    })
    win.columnFeeds = Array.from(states.keys())
    win.discover(win.columnFeeds)
    for (let i = 0; i < win.columnFeeds.length; ++i) {
        const lane = win.paneAt(i)
        const state = states.get(win.columnFeeds[i])
        if (!state) { backend.visit("home", "", 0, i); continue }
        const places = {}
        for (const entry of state.places) places[entry.page + "/" + entry.arg] = entry
        lane.places = places
        lane.history = state.history
        lane.keyboard = state.keyboard
        lane.restore = state.current
        backend.visit(state.current.page, state.current.arg, state.current.depth || 0, i, state.current.pageStart || "", state.current.expansion || {})
    }
    win.columnIndex = win.columnFeeds.indexOf(selected)
    win.firstColumn = Math.max(0, win.order.indexOf(saved.first || selected))
    return true
}
