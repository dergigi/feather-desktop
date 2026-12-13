// Adapted from Feather's AccountSettings (MIT, Gigi).
import { mkdirSync } from 'node:fs'
import { homedir } from 'node:os'
import { join } from 'node:path'
import { DatabaseSync } from 'node:sqlite'
import { setTimeout as delay } from 'node:timers/promises'
import { verifyEvent } from 'nostr-tools/pure'
import { normalizeURL } from 'nostr-tools/utils'
import { approve, hex, now } from './signer.js'
import { defaults, signerRoutes } from './relays.js'

const identifier = 'org.dergigi.feather/settings'
const categories = ['replies', 'reactions', 'zaps', 'reposts', 'mentions']
const initial = { showSensitive: false, proofOfWork: true, filters: 0 }
const stale = 'Settings changed elsewhere. Your local edit is saved. Review your settings before changing them again.'
const offline = 'Could not refresh settings. Your local preferences were kept.'
const storageError = 'Could not save your settings on this device.'
function stop(warning) { throw Object.assign(Error(warning), { warning }) }

function preferences(value) {
  const result = {}
  for (const key of ['showSensitive', 'proofOfWork']) {
    if (typeof value?.[key] === 'boolean') result[key] = value[key]
  }
  if (Number.isInteger(value?.filters) && value.filters >= 0 && value.filters <= 31)
    result.filters = value.filters
  return result
}

// Each write compares the snapshot read before starting a signer or relay
// operation. A second window can update the account without losing its edit.
function open(owner) {
  if (!hex.test(owner)) stop(storageError)
  const folder = join(process.env.XDG_DATA_HOME || join(homedir(), '.local/share'), 'feather-desktop', 'settings')
  mkdirSync(folder, { recursive: true, mode: 0o700 })
  const mask = process.umask(0o077)
  let db
  try {
    db = new DatabaseSync(join(folder, owner + '.sqlite'))
    db.exec(`PRAGMA synchronous=FULL;
      PRAGMA busy_timeout=1000;
      CREATE TABLE IF NOT EXISTS preferences (id INTEGER PRIMARY KEY, version INTEGER, data TEXT);
      INSERT OR IGNORE INTO preferences VALUES (1, 0, '{}');`)
    const read = db.prepare('SELECT version,data FROM preferences WHERE id=1')
    const update = db.prepare('UPDATE preferences SET data=?,version=version+1 WHERE id=1 AND version=?')
    return {
      close: () => db.close(),
      load: () => {
        const { version, data } = read.get()
        return { version, ...JSON.parse(data) }
      },
      check: version => { if (version !== read.get().version) stop(stale) },
      save(state) {
        const { version, ...data } = state
        if (!update.run(JSON.stringify(data), version).changes) stop(stale)
        state.version++
      }
    }
  } catch {
    db?.close()
    stop(storageError)
  } finally { process.umask(mask) }
}

export function readSettings(account, local) {
  const fallback = { ...initial, ...preferences(local) }
  let store
  try {
    store = open(account.pubkey)
    return { ...fallback, ...preferences(store.load().values) }
  } catch { return { ...fallback, warning: 'Could not read the saved settings.' } }
  finally { store?.close() }
}

function encode(values) {
  return JSON.stringify({
    version: 1, showSensitive: values.showSensitive, proofOfWork: values.proofOfWork,
    notificationFilters: categories.filter((_, i) => values.filters & (1 << i))
  })
}

async function decrypt(account, event, filters) {
  try {
    const plain = await account.signer.nip44Decrypt(account.pubkey, event.content)
    if (typeof plain !== 'string' || plain.length > 4096) throw Error()
    const { version, showSensitive, proofOfWork, notificationFilters } = JSON.parse(plain)
    if (version !== 1 || typeof showSensitive !== 'boolean' || typeof proofOfWork !== 'boolean') throw Error()
    // Older Android versions did not write the notification selection.
    if (notificationFilters !== undefined) {
      if (!Array.isArray(notificationFilters) || notificationFilters.length > 32 ||
          notificationFilters.some(name => typeof name !== 'string')) throw Error()
      filters = categories.reduce((mask, name, i) => notificationFilters.includes(name) ? mask | (1 << i) : mask, 0)
    }
    return { showSensitive, proofOfWork, filters }
  } catch { stop('Could not unlock these settings. Your local preferences were kept.') }
}

function encrypted(content) {
  if (typeof content !== 'string' || content.length > 8192) return false
  const bytes = Buffer.from(content, 'base64')
  return bytes.length >= 99 && bytes[0] === 2 && bytes.toString('base64') === content
}

function valid(event, owner) {
  return event.kind === 30078 && event.pubkey === owner &&
    Number.isSafeInteger(event.created_at) && event.created_at >= 0 && event.created_at <= now() + 600 &&
    event.tags.length <= 5000 && event.tags.find(t => t[0] === 'd')?.[1] === identifier &&
    encrypted(event.content) && verifyEvent(event)
}

function newer(a, b) {
  return a && (!b || a.created_at > b.created_at || (a.created_at === b.created_at && a.id < b.id))
}

function secure(routes) {
  const valid = []
  for (const raw of routes || []) {
    if (typeof raw !== 'string' || raw.length > 2048) continue
    const url = URL.parse(raw)
    if (url?.protocol !== 'wss:' || url.username || url.password || url.hash || url.port === '0') continue
    valid.push(normalizeURL(url.href))
  }
  const relays = signerRoutes([...new Set(valid)])
  return relays.length ? relays : defaults
}

// A timed-out subscription must not be interpreted as a complete, empty
// result. The relay library synthesizes EOSE later than our own deadline.
async function query(pool, route, owner) {
  let relay
  try { relay = await pool.ensureRelay(route, { connectionTimeout: 8000 }) }
  catch { return {} }
  return new Promise(resolve => {
    let sub, event, ended = false
    const timer = setTimeout(() => finish(false), 8000)
    function finish(complete, closed = false, invalid = false) {
      if (ended) return
      ended = true
      clearTimeout(timer)
      resolve({ complete, invalid, event })
      if (!closed && sub && !sub.closed) sub.close()
    }
    sub = relay.subscribe([{ kinds: [30078], authors: [owner], '#d': [identifier], limit: 1 }], {
      eoseTimeout: 60000,
      onevent(candidate) {
        if (!valid(candidate, owner)) return finish(false, false, true)
        if (newer(candidate, event)) event = candidate
      },
      oninvalidevent() { finish(false) },
      oneose() { finish(true) },
      onclose() { finish(false, true) }
    })
  })
}

async function latest(pool, routes, owner) {
  const results = await Promise.all(routes.map(route => query(pool, route, owner)))
  if (results.some(r => r.invalid)) stop('Unsupported settings event. Your local preferences were kept.')
  let event
  for (const result of results) if (newer(result.event, event)) event = result.event
  const completed = results.filter(r => r.complete)
  if (event ? !completed.some(r => r.event?.id === event.id) : completed.length !== routes.length) stop(offline)
  return event
}

function record(state, event) {
  state.base = { id: event.id, created_at: event.created_at }
  state.revision = event.created_at
  delete state.pending
  delete state.edited
  delete state.signed
}

// Save each edit before waiting for a relay, debounce timer or signer prompt.
export function saveChanges(account, local, changes) {
  const store = open(account.pubkey)
  try {
    const delta = preferences(changes)
    const state = store.load()
    state.values = { ...initial, ...preferences(local), ...preferences(state.values), ...delta }
    state.pending = { ...preferences(state.pending), ...delta }
    state.revision = Math.max(now(), (state.revision || 0) + 1)
    state.edited ||= {}
    for (const key of Object.keys(delta)) state.edited[key] = state.revision
    delete state.signed
    store.save(state)
    return state.version
  } finally { store.close() }
}

export async function syncSettings({ account, pool, routes, changes, local, active, savedVersion }) {
  const owner = account.pubkey
  const delta = preferences(changes)
  let values = { ...initial, ...preferences(local) }
  if (!active()) return values
  let store, state
  function check() {
    if (!active() || account.pubkey !== owner) stop('Settings sync cancelled.')
    store.check(state.version)
  }
  function save() {
    check()
    try { store.save(state) }
    catch (error) { stop(error.warning || storageError) }
  }
  try {
    store = open(owner)
    state = store.load()
    if (savedVersion && state.version !== savedVersion) stop(stale)
    values = state.values = { ...values, ...preferences(state.values) }

    const relays = secure(routes)
    const remote = await latest(pool, relays, owner)
    check()
    if (state.signed && remote?.id === state.signed.id) {
      record(state, remote)
      save()
      return values
    }
    if (newer(remote, state.base)) {
      const decoded = await decrypt(account, remote, values.filters)
      check()
      values = state.values = { ...decoded, ...state.pending }
      if (!state.pending || Object.keys(state.pending).every(key => values[key] === decoded[key])) {
        record(state, remote)
        save()
        return values
      }
      // A fresh filter toggle is not permission to re-date an old pending
      // sensitive-content preference over a newer edit from another device.
      for (const key of Object.keys(state.pending)) {
        if (values[key] === decoded[key]) {
          delete state.pending[key]
          delete state.edited[key]
        } else if (!Object.hasOwn(delta, key) && remote.created_at >= state.edited[key]) stop(stale)
      }
      state.base = { id: remote.id, created_at: remote.created_at }
      state.revision = Math.max(state.revision, remote.created_at + 1)
      delete state.signed
      save()
    }
    if (!state.pending) return values
    if (remote?.id !== state.base?.id) stop(offline)
    if (state.revision > now() + 60) stop('Check your clock before syncing settings.')

    if (!state.signed) {
      const content = await account.signer.nip44Encrypt(owner, encode(values))
      check()
      if (!encrypted(content)) stop('Your signer could not encrypt these settings. No update sent.')
      const tags = [['d', identifier]]
      const signed = await approve(account, { kind: 30078, created_at: state.revision, tags, content })
      check()
      // Keep exactly the signed fields and retry the same event after an
      // uncertain acknowledgement. Local preferences never go to the relay.
      state.signed = { id: signed.id, pubkey: owner, kind: 30078, created_at: state.revision, tags, content, sig: signed.sig }
      save()
    }
    const event = state.signed
    if (!valid(event, owner) || event.created_at !== state.revision || !newer(event, state.base)) stop(stale)
    for (let attempt = 0; attempt < 3; attempt++) {
      if (attempt) await delay(attempt === 1 ? 1000 : 3000)
      check()
      const current = await latest(pool, relays, owner)
      check()
      if (current?.id !== event.id) {
        if (current?.id !== state.base?.id) stop(stale)
        try { await Promise.any(pool.publish(relays, event, { maxWait: 15000 })) }
        catch { continue }
      }
      check()
      record(state, event)
      save()
      return values
    }
    stop('No relay confirmed these settings. Your local change is saved for retry.')
  } catch (error) {
    if (!state) return { ...values, ...delta, warning: storageError }
    const warning = error.warning || 'Could not sync settings. Your local preferences were kept.'
    if (warning === stale) return { ...readSettings(account, values), warning }
    return { ...values, warning }
  } finally { store?.close() }
}
