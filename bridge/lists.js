// Adapted from Feather's FollowLists, HashtagFollowing and MutedWordEditing (MIT, Gigi).
import { setTimeout as delay } from 'node:timers/promises'
import { verifyEvent } from 'nostr-tools/pure'
import { normalizeURL } from 'nostr-tools/utils'
import { approve, hex, now } from './signer.js'
import { defaults, signerRoutes } from './relays.js'

function fail(publicMessage) {
  throw Object.assign(Error(publicMessage), { publicMessage })
}

const privateKinds = [10000, 10015, 30000]
const limit = kind => privateKinds.includes(kind) ? 262144 : 32768
const changed = 'Your list or relay settings changed. Review the latest version and try again.'

function validTags(tags) {
  return Array.isArray(tags) && tags.length <= 5000 &&
    tags.every(tag => Array.isArray(tag) && tag.every(field => typeof field === 'string'))
}

function valid(event, owner, kind) {
  return event.kind === kind && event.pubkey === owner && validTags(event.tags)
    && (kind !== 30000 || event.tags.find(tag => tag[0] === 'd')?.[1] === 'mute')
    && typeof event.content === 'string' && event.content.length <= limit(kind)
    && Number.isSafeInteger(event.created_at) && event.created_at >= 0 && event.created_at <= now() + 600
    && verifyEvent(event)
}

function latest(a, b) {
  if (!a || !b) return a || b
  return b.created_at > a.created_at || (b.created_at === a.created_at && b.id < a.id) ? b : a
}

function routes(event) {
  const reads = new Set(), writes = new Set()
  for (const [name, raw, marker] of event?.tags || []) {
    if (name !== 'r' || !raw || raw.length > 2048) continue
    const url = URL.parse(raw)
    if (url?.protocol !== 'wss:' || !url.hostname || url.username || url.password || url.hash || url.port === '0') continue
    const relay = normalizeURL(url.href)
    if (!signerRoutes([relay]).length) continue
    if (marker === undefined || marker === 'write') writes.add(relay)
    if (marker === undefined || marker === 'read') reads.add(relay)
  }
  const publish = [...new Set([...writes, ...defaults.slice(0, 3).map(normalizeURL)])]
  const read = [...new Set([...publish, ...[...reads].slice(0, 4)])]
  if (read.length > 32) fail('Too many relays to refresh your list safely.')
  return { publish, read }
}

// SimplePool.querySync folds disconnects and timeouts into successful empty
// results. Count only real EOSEs. Still remember newer events seen before a
// disconnect so an older version on a different relay cannot replace them.
async function query(pool, url, owner, kind) {
  let relay
  try { relay = await pool.ensureRelay(url, { connectionTimeout: 10000 }) }
  catch { return {} }
  const filter = { kinds: [kind], authors: [owner], limit: 1 }
  if (kind === 30000) filter['#d'] = ['mute']
  return new Promise(resolve => {
    let sub, event, done = false
    const deadline = setTimeout(() => finish(false), 12000)
    function finish(completed, closed = false, invalid = false) {
      if (done) return
      done = true
      clearTimeout(deadline)
      resolve({ completed, event, invalid })
      if (!closed && sub && !sub.closed) sub.close()
    }
    try {
      sub = relay.subscribe([filter], {
        // The library synthesizes EOSE on timeout. Our own timer fires first.
        eoseTimeout: 60000,
        onevent(candidate) {
          if (done) return
          if (!valid(candidate, owner, kind)) return finish(false, false, true)
          event = latest(event, candidate)
        },
        oninvalidevent() { finish(false) },
        oneose() { finish(true) },
        onclose() { finish(false, true) }
      })
    } catch { finish(false) }
  })
}

export async function unlockList({ account, event }) {
  const { pubkey, signer } = account
  if (!privateKinds.includes(event?.kind) || !valid(event, pubkey, event.kind))
    fail('Could not verify this private list for your account.')
  if (!event.content.trim()) return []
  let plaintext
  try {
    plaintext = event.content.includes('?iv=')
      ? await signer.nip04Decrypt(pubkey, event.content)
      : await signer.nip44Decrypt(pubkey, event.content)
  } catch { fail('Your signer could not unlock the list. Check the approval request.') }
  if (typeof plaintext !== 'string' || plaintext.length > limit(event.kind)) fail('Invalid private list size.')
  let tags
  try { tags = JSON.parse(plaintext) }
  catch { fail('Could not read the private list. Your list was left unchanged.') }
  if (!validTags(tags)) fail('Invalid private list. Your list was left unchanged.')
  return tags
}

async function encrypt(account, tags) {
  const plaintext = JSON.stringify(tags)
  if (tags.length > 5000 || plaintext.length > limit(10000)) fail('The private list is too large.')
  let ciphertext
  try { ciphertext = await account.signer.nip44Encrypt(account.pubkey, plaintext) }
  catch { fail('Your signer could not encrypt the private list. No update sent.') }
  // Reject plaintext, empty responses and malformed NIP-44 envelopes before
  // constructing an event whose content will be publicly visible.
  if (typeof ciphertext !== 'string' || ciphertext.length > limit(10000)
      || !/^[a-zA-Z0-9+/]+={0,2}$/.test(ciphertext)) fail('Your signer returned invalid encrypted data.')
  const bytes = Buffer.from(ciphertext, 'base64')
  if (bytes.length < 99 || bytes[0] !== 2 || bytes.toString('base64') !== ciphertext)
    fail('Your signer returned invalid encrypted data.')
  return ciphertext
}

function normalize(tag, value) {
  if (typeof value !== 'string') return
  if (tag === 'p') return hex.test(value) ? value : undefined
  if (tag === 'word') return value.trim().toLowerCase()
  if (tag === 't') {
    const hashtag = value.replace(/^#/, '')
    if (hashtag.length <= 128 && !/\s/.test(hashtag)) return hashtag.toLowerCase()
  }
}

// Keep only the names used for Home. Never cache the unencrypted list or
// carry other private NIP-51 fields into a desktop keyring session.
export function privateInterests(tags) {
  const names = new Set()
  if (validTags(tags)) {
    for (const [kind, value] of tags) {
      if (kind !== 't') continue
      const tag = normalize('t', value)
      if (tag) names.add(tag)
      if (names.size === 256) break
    }
  }
  return [...names].map(name => ['t', name])
}

async function edit(account, base, kind, tag, target, add) {
  let content = base?.content || ''
  let tags = base?.tags || []
  let privateTags = kind !== 3 && content.trim() ? await unlockList({ account, event: base }) : undefined
  const matches = entry => entry[0] === tag && normalize(tag, entry[1]) === target
  const privateMatch = !!privateTags?.some(matches)
  if ((privateMatch || tags.some(matches)) === add) return { unchanged: true, privateTags }

  if (base?.kind === 30000) tags = tags.filter(entry => entry[0] !== 'd' || entry[1] !== 'mute')
  if (kind === 10015 && add) {
    const followed = new Set([...tags, ...(privateTags || [])]
      .filter(entry => entry[0] === 't').map(entry => normalize('t', entry[1])).filter(Boolean))
    if (followed.size >= 256) fail('Feather supports up to 256 followed hashtags.')
  }
  if (!add) tags = tags.filter(entry => !matches(entry))
  else if (kind !== 10000) tags = [...tags, [tag, target]]
  // New mutes are always private. Preserve the original ciphertext byte for
  // byte when only public entries change, including legacy NIP-04 content.
  if ((add && kind === 10000) || (!add && privateMatch)) {
    privateTags = add ? [...(privateTags || []), [tag, target]] : privateTags.filter(entry => !matches(entry))
    content = await encrypt(account, privateTags)
  }
  if (tags.length > 5000 || content.length > limit(kind)) fail('The list is too large.')
  return { tags, content, privateTags }
}

// The parent serializes signer requests and updates known in place as the
// reader discovers changes. Retain the newest verified observations for this
// edit, even when a later query reaches a different subset of the relays.
export async function editList({ pool, account, kind, tag, target, add, allowCreate = false, known = {} }) {
  const owner = account.pubkey
  const supported = (kind === 3 && tag === 'p') || (kind === 10015 && tag === 't')
    || (kind === 10000 && ['word', 'p'].includes(tag))
  if (!supported || typeof add !== 'boolean' || !target || normalize(tag, target) !== target
      || (tag === 'word' && target.length > 256) || (tag === 'p' && target === owner))
    fail('Invalid list entry.')
  const observed = new Map()
  function current(type) {
    const cached = known[type]
    if (cached && !valid(cached, owner, type)) fail('Could not verify the saved list. Refresh before editing.')
    const event = latest(observed.get(type), cached)
    if (event) observed.set(type, event)
    return event
  }

  async function discover(type, relays) {
    const results = await Promise.all(relays.map(url => query(pool, url, owner, type)))
    if (results.some(result => result.invalid)) fail('A relay returned an unsupported list. No update sent.')
    const event = results.reduce((best, result) => latest(best, result.event), current(type))
    if (event) observed.set(type, event)
    const completed = results.filter(result => result.completed)
    if (completed.length < 2)
      fail('Could not refresh your account. Only ' + completed.length + ' of ' + relays.length + ' relays finished.')
    if (type !== 10002) {
      if (!event && completed.length !== relays.length)
        fail('Some relays did not answer. Feather cannot confirm that your list is empty.')
      if (event && !completed.some(result => result.event?.id === event.id))
        fail('No relay confirmed the latest known list. Refresh before editing.')
    }
    return event
  }

  const relayList = await discover(10002, routes(current(10002)).read)
  const { read, publish } = routes(relayList)
  async function fresh() {
    const event = await discover(kind, read)
    if (kind === 10000 && !event) return discover(30000, read)
    return event
  }
  const base = await fresh()
  function checkCurrent() {
    const list = current(kind) || (kind === 10000 ? current(30000) : undefined)
    if (account.pubkey !== owner || current(10002)?.id !== relayList?.id || list?.id !== base?.id) fail(changed)
  }
  checkCurrent()
  // A new mute is already confirmed as a private operation. New public
  // follow and interest lists need a separate creation confirmation.
  if (!base && (!add || (kind !== 10000 && allowCreate !== true))) return { missing: true }
  const { tags, content, privateTags, unchanged } = await edit(account, base, kind, tag, target, add)
  checkCurrent()
  if (unchanged) return { event: base, privateTags }
  const created_at = Math.max(now(), (base?.created_at || 0) + 1)
  if (created_at > now() + 60) fail('The list is dated in the future. Check your clock.')
  const event = await approve(account, { kind, created_at, tags, content })
    .catch(() => fail('Your signer did not approve this list change.'))

  for (let attempt = 0; attempt < 3; attempt++) {
    if (attempt) await delay(attempt * 1000)
    const [routing, list] = await Promise.all([discover(10002, read), fresh()])
    if (list?.id === event.id) return { event, privateTags }
    if (routing?.id !== relayList?.id || list?.id !== base?.id) fail(changed)
    checkCurrent()
    try {
      await Promise.any(pool.publish(publish, event, { maxWait: 15000 }))
      return { event, privateTags }
    } catch { /* Recheck the baseline before retrying this exact signature. */ }
  }
  fail('No relay confirmed your list change. Refresh before trying again.')
}
