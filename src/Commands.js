.pragma library

// Only shortcuts that opt in are executable. Capture the actual handler
// before the modal palette disables the reader, including dynamic delegates.
const shortcuts = new Set()

function available() {
    const commands = new Map()
    for (const key of shortcuts) {
        if (!key.enabled || !key.applicable || !key.command) continue
        // Never guess between two handlers for the same action.
        commands.set(key.command, commands.has(key.command) ? null : key)
    }
    return commands
}

function run(key) {
    if (key && shortcuts.has(key) && key.enabled && key.applicable) key.activated()
}
