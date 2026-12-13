.pragma library

// Keep only navigation data. Never serialize a delegate, a search string,
// or a thread's original URL (which may include private relay hints).
function privateText(value) {
    return /[\x00-\x1f\x7f]|nsec1|bunker:|nostr\+walletconnect:/i.test(value)
}

function anchor(value) {
    if (typeof value !== "string" || privateText(value)) return ""
    return /^(?:[a-f0-9]{64}(?:\/[0-9]{1,3}|:[a-f0-9]{64})?|#[^\s]{1,128})$/.test(value) ? value : ""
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
    return {page, arg, id: anchor(entry.id), first: anchor(entry.first), top: !!entry.top,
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
    for (let i = 0; i < win.createdColumns; i++) {
        const lane = win.paneAt(i)
        if (!lane) return ""
        const current = lane.restore ? Object.assign({}, lane.restore, {page: lane.view.mode, arg: lane.view.target})
                                     : lane.position()
        columns.push(column({current, history: lane.history, places: Object.values(lane.places),
                             keyboard: lane.keyboard}, feeds, backend))
    }
    const value = JSON.stringify({version: 1, owner, columns, selected: win.columnIndex, first: win.firstColumn})
    return value.length <= 524288 ? value : ""
}

function restore(win, owner, backend, value) {
    if (typeof value !== "string" || !value || value.length > 524288) return
    let saved
    try { saved = JSON.parse(value) } catch (_) { return }
    if (saved?.version !== 1 || saved.owner !== owner || !Array.isArray(saved.columns)
        || !saved.columns.length || saved.columns.length > 6 || saved.columns.some(item => !item)) return
    const feeds = win.selector.all.map(item => item[0]).concat("lookup")
    const columns = saved.columns.map(item => column(item, feeds, backend))
    win.createdColumns = columns.length
    for (let i = 0; i < columns.length; ++i) {
        const lane = win.paneAt(i)
        const state = columns[i]
        const places = {}
        for (const entry of state.places) places[entry.page + "/" + entry.arg] = entry
        lane.places = places
        lane.history = state.history
        lane.keyboard = state.keyboard
        lane.restore = state.current
        backend.visit(state.current.page, state.current.arg, state.current.depth || 0, i)
    }
    const valid = i => Number.isInteger(i) && i >= 0 && i < columns.length
    win.firstColumn = valid(saved.first) ? saved.first : 0
    win.columnIndex = valid(saved.selected) ? saved.selected : 0
    return true
}
