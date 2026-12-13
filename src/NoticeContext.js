.pragma library

// Match Android's preview bounds. Names and notes are untrusted plain text.
function preview(value) {
    if (typeof value !== "string") return ""
    const text = value.slice(0, 161).replace(/[\u202a-\u202e\u2066-\u2069]/g, "")
        .replace(/\s+/g, " ").trim()
    if (/nsec1|ncryptsec1|(?:nostr\+?walletconnect|bunker|nostrconnect):\/\//i.test(text)) return ""
    if (!text || (text.length <= 64 && value.length <= 161)) return text
    return text.slice(0, 64).replace(/[\ud800-\udbff]$/, "") + "…"
}

function shortKey(key) {
    if (!key) return ""
    return key.length <= 12 ? key : key.slice(0, 8) + "…" + key.slice(-4)
}

function profileName(key, name) {
    return preview(name) || shortKey(key)
}
