import { randomBytes } from 'node:crypto'
import { generateSecretKey, getPublicKey, getEventHash, verifyEvent } from 'nostr-tools/pure'
import { BunkerSigner, createNostrConnectURI, parseBunkerInput } from 'nostr-tools/nip46'
import { setTimeout as delay } from 'node:timers/promises'
import qr from 'qrcode-generator'

const approvalTimeout = 180000
export const hex = /^[a-f0-9]{64}$/
export { defaults } from './relays.js'
import { signerRoutes } from './relays.js'
export const now = () => Math.floor(Date.now() / 1000)

export function secureRelays(relays) {
  if (!relays.length || relays.length > 8 || relays.some(r => new URL(r).protocol !== 'wss:'))
    throw Error('Expected secure relays')
  return relays
}

export function invite(relays) {
  const key = generateSecretKey()
  const uri = createNostrConnectURI({
    clientPubkey: getPublicKey(key), relays: secureRelays(relays),
    secret: randomBytes(16).toString('hex'), name: 'Feather Desktop',
    url: 'https://github.com/dergigi/feather-desktop'
  })
  const code = qr(0, 'M')
  code.addData(uri)
  code.make()
  return { key, uri, image: code.createDataURL(5, 20) }
}

// All operations on one account share one Amber prompt. Keep the queue here
// so mining, invoice lookup and relay publication can proceed independently.
function sessionSigner(remote) {
  const pending = new Set()
  let running = false, closed = false

  async function drain() {
    if (running) return
    running = true
    // Set iteration follows insertion order, including requests added while
    // awaiting the current reply. A cancelled prompt already sent to Amber
    // still occupies this slot until it answers or times out.
    for (const job of pending) {
      try { job.resolve(await job.run()) }
      catch (error) { job.reject(error) }
      finally { job.remove() }
    }
    running = false
  }

  function enqueue(run, signal) {
    return new Promise((resolve, reject) => {
      if (closed) throw Error('Signer session closed')
      signal?.throwIfAborted()
      const job = {
        run, resolve, reject,
        remove() {
          pending.delete(job)
          signal?.removeEventListener('abort', cancel)
        },
        cancel
      }
      function cancel() {
        job.remove()
        reject(signal?.reason || Error('Signer request cancelled'))
      }
      signal?.addEventListener('abort', cancel, { once: true })
      pending.add(job)
      drain()
    })
  }

  return {
    signEvent: (event, signal) => enqueue(() => remote.signEvent(event), signal),
    nip04Encrypt: (key, text, signal) => enqueue(() => remote.nip04Encrypt(key, text), signal),
    nip04Decrypt: (key, text, signal) => enqueue(() => remote.nip04Decrypt(key, text), signal),
    nip44Encrypt: (key, text, signal) => enqueue(() => remote.nip44Encrypt(key, text), signal),
    nip44Decrypt: (key, text, signal) => enqueue(() => remote.nip44Decrypt(key, text), signal),
    close() {
      if (closed) return
      closed = true
      for (const job of pending) job.cancel()
      remote.close().catch(() => {})
    }
  }
}

export async function connect(pool, input, pair, signal) {
  const params = { pool, timeout: 300000, skipSwitchRelays: true }
  const key = pair?.key || generateSecretKey()
  let signer
  if (pair) {
    // A disconnected relay must not invalidate a code already on the phone.
    while (!signer) {
      signal.throwIfAborted()
      try {
        signer = await BunkerSigner.fromURI(pair.key, pair.uri, params, signal)
      } catch (error) {
        if (!error.message?.includes('subscription closed')) throw error
        await delay(2500, undefined, { signal })
      }
    }
  } else {
    if (!input.startsWith('bunker://')) throw Error('Expected a bunker link')
    const bp = await parseBunkerInput(input)
    if (!bp || !hex.test(bp.pubkey)) throw Error('Invalid signer')
    bp.relays = secureRelays(signerRoutes(bp.relays))
    signer = BunkerSigner.fromBunker(key, bp, params)
    await signer.connect()
  }
  const pubkey = await signer.getPublicKey()
  params.timeout = approvalTimeout
  if (!hex.test(pubkey)) throw Error('Invalid identity')
  const { pubkey: remote, relays } = signer.bp
  return { signer: sessionSigner(signer), pubkey, session: { remote, relays, pubkey, client: Buffer.from(key).toString('hex') } }
}

export async function resume(pool, session) {
  const { remote, client, relays, pubkey } = session
  if (![remote, client, pubkey].every(s => hex.test(s))) throw Error('Invalid session')
  const params = { pool, timeout: 90000 }
  const signer = BunkerSigner.fromBunker(Buffer.from(client, 'hex'),
    { pubkey: remote, relays: secureRelays(signerRoutes(relays)), secret: null }, params)
  if (await signer.getPublicKey() !== pubkey) throw Error('Account changed')
  params.timeout = approvalTimeout
  return { signer: sessionSigner(signer), pubkey, session }
}

// A valid signature alone does not establish that the signer returned what we requested.
export async function approve({ signer, pubkey }, template, signal) {
  const snapshot = structuredClone(template)
  const expected = getEventHash({ ...snapshot, pubkey })
  const event = await signer.signEvent(snapshot, signal)
  signal?.throwIfAborted()
  const clean = JSON.parse(JSON.stringify(event))
  if (clean.pubkey !== pubkey || clean.id !== expected || !verifyEvent(clean))
    throw Error('Signer response did not match request')
  return clean
}

function original(row) {
  const { id, pubkey, kind, created_at, tags, content, sig } = row.original
  const event = { id, pubkey, kind, created_at, tags, content, sig }
  if (id !== row.id || pubkey !== row.author || kind !== row.kind || !verifyEvent(event))
    throw Error('Invalid original event')
  return event
}

function deletion(ids, kind) {
  if (!Array.isArray(ids) || !ids.length || ids.some(id => !hex.test(id))) throw Error('Invalid deletion target')
  const tags = [...new Set(ids)].sort().map(id => ['e', id])
  tags.push(['k', String(kind)])
  return { kind: 5, created_at: now(), tags, content: '' }
}

export function postDeletion(raw, owner, created) {
  const event = original({ original: raw, author: owner, id: raw.id, kind: raw.kind })
  if (![1, 20, 1111].includes(event.kind) || !Number.isSafeInteger(created) || Math.abs(created - now()) > 60)
    throw Error('Invalid deletion request')
  return { ...deletion([event.id], event.kind), created_at: created }
}

// Match ReactionChoices::choice, including emoji sequences with selectors,
// joiners, keycaps and flags. Custom shortcodes require their exact image URL.
function validReaction(value, image) {
  if (typeof value !== 'string' || value.length < 1 || value.length > 64) return false
  if (image) {
    if (typeof image !== 'string' || image.length > 2048 || !/^:[a-zA-Z0-9_-]+:$/.test(value) ||
        !/^https:\/\//i.test(image) || /[\s\\]/.test(image)) return false
    const url = URL.parse(image)
    return url?.protocol === 'https:' && url.hostname && !url.username && !url.password && !url.port
  }
  const symbol = /[\u{1f000}-\u{1faff}\u2190-\u21ff\u2300-\u27bf\u2b00-\u2bff©®‼⁉™ℹ〰〽㊗㊙\u20e3]/u
  const modifier = /[0-9#*\u200d\ufe0e\ufe0f\u{e0020}-\u{e007f}]/u
  return symbol.test(value) && [...value].every(c => symbol.test(c) || modifier.test(c))
}

function social(action, row, value, pubkey, relay) {
  const event = original(row)
  if (action === 'undoReaction' || action === 'undoRepost') {
    const reaction = action === 'undoReaction'
    const id = reaction ? row.ownReaction : row.ownRepost
    const ids = reaction ? row.ownReactionIds : row.ownRepostIds
    if (!hex.test(id) || id === event.id || ids?.includes(event.id)) throw Error('Missing prior action')
    const kind = reaction ? 7 : row.ownRepostKind || (event.kind === 1 ? 6 : 16)
    if (!reaction && ![6, 16].includes(kind)) throw Error('Invalid repost kind')
    return deletion([id, ...(ids || [])], kind)
  }

  const reaction = action === 'react'
  if (reaction && !validReaction(value, row.emojiImage))
    throw Object.assign(Error('Invalid reaction'), { publicMessage: 'Choose an emoji or paste a Unicode emoji.' })
  if (!reaction && row.ownRepost) throw Error('Already reposted')
  const hint = row.hint || (relay && relay.startsWith('wss://') ? relay : '')
  const reference = ['e', event.id, hint]
  if (reaction) reference.push(event.pubkey)
  const tags = [reference, ['p', event.pubkey]]
  const kind = reaction ? 7 : event.kind === 1 ? 6 : 16
  if (kind !== 6) tags.push(['k', String(event.kind)])
  if (reaction && row.emojiImage) tags.push(['emoji', value.slice(1, -1), row.emojiImage])
  if (event.kind >= 30000 && event.kind < 40000) {
    const identifier = event.tags.find(tag => tag[0] === 'd')?.[1]
    if (identifier !== undefined) tags.push(['a', event.kind + ':' + event.pubkey + ':' + identifier, hint])
  }
  if (reaction) return { kind, created_at: now(), tags, content: value }

  tags.push(['client', 'Feather Desktop'])
  // A protected event can be referenced but must never be embedded in a repost.
  const content = event.tags.some(tag => tag[0] === '-') ? '' : JSON.stringify(event)
  return { kind, created_at: now(), tags, content: content.length <= 64000 ? content : '' }
}

function externalKind(identifier) {
  if (/^https?:\/\//.test(identifier)) return 'web'
  if (identifier.startsWith('#') && identifier.length > 1) return '#'
  return ['podcast:item:guid', 'podcast:publisher:guid', 'podcast:guid', 'isbn', 'geo', 'iso3166', 'isan', 'doi']
    .find(prefix => identifier.startsWith(prefix + ':'))
}

// NIP-22 separates the original discussion from the immediate parent.
// Older comments can omit K or P. Only infer values from known references.
function commentRoot(row, hint) {
  const parent = row.address ? ['A', row.address, hint] : ['E', row.id, hint, row.author]
  const fallback = [parent, ['K', String(row.kind)], ['P', row.author, hint]]
  if (row.kind !== 1111 && row.kind !== 1244) return fallback
  const type = row.rootType ?? (row.rootAddress ? 'A' : 'E')
  const relay = row.rootHint || ''
  const author = hex.test(row.rootAuthor) ? row.rootAuthor : ''
  const tags = []
  if (type === 'A') {
    const address = /^(3[0-9]{4}):([a-f0-9]{64}):/.exec(row.rootAddress)
    if (!address) return fallback
    return [['A', row.rootAddress, relay], ['K', address[1]], ['P', address[2], relay]]
  }
  if (type === 'E' && hex.test(row.root) && /^\d{1,5}$/.test(row.rootKind) && +row.rootKind <= 65535) {
    tags.push(author ? ['E', row.root, relay, author] : ['E', row.root, relay], ['K', String(+row.rootKind)])
  } else if (type === 'I' && row.rootIdentifier?.trim()) {
    const kind = row.rootKind?.trim() || externalKind(row.rootIdentifier)
    if (!kind) return fallback
    tags.push(['I', row.rootIdentifier], ['K', kind])
  } else return fallback
  if (author) tags.push(['P', author, relay])
  return tags
}

export function note(action, row, text, pubkey, relay) {
  if (['react', 'repost', 'undoReaction', 'undoRepost'].includes(action))
    return social(action, row, text, pubkey, relay)
  if (!['compose', 'reply'].includes(action)) throw Error('Unsupported action')
  const content = text.trim()
  if (!content || content.length > 64000) throw Error('Invalid note')
  const tags = []
  if (action !== 'compose') {
    if (!hex.test(row.id) || !hex.test(row.author)) throw Error('Invalid note reference')
    const hint = row.hint || ''
    if (!Number.isInteger(row.kind) || row.kind < 0 || row.kind > 65535) throw Error('Invalid parent kind')
    if (row.kind !== 1) {
      tags.push(...commentRoot(row, hint))
      if (row.address) tags.push(['a', row.address, hint])
      tags.push(['e', row.id, hint, row.author], ['k', String(row.kind)], ['p', row.author, hint])
      return { kind: 1111, created_at: now(), tags, content }
    }
    const root = row.root || row.id
    if (!hex.test(root)) throw Error('Invalid root')
    const author = root === row.id ? row.author : hex.test(row.rootAuthor) ? row.rootAuthor : ''
    tags.push(['e', root, root === row.id ? hint : row.rootHint || '', 'root', author])
    if (root !== row.id) tags.push(['e', row.id, hint, 'reply', row.author])
    const people = new Set([row.author])
    for (const key of row.participants || []) {
      if (people.size >= 64) break
      if (hex.test(key)) people.add(key)
    }
    for (const key of people) tags.push(['p', key])
  }
  return { kind: 1, created_at: now(), tags, content }
}
