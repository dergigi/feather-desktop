import { randomBytes } from 'node:crypto'
import { generateSecretKey, getPublicKey, getEventHash, verifyEvent } from 'nostr-tools/pure'
import { BunkerSigner, createNostrConnectURI, parseBunkerInput } from 'nostr-tools/nip46'
import { setTimeout as delay } from 'node:timers/promises'
import qr from 'qrcode-generator'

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
  params.timeout = 90000
  if (!hex.test(pubkey)) throw Error('Invalid identity')
  const { pubkey: remote, relays } = signer.bp
  return { signer, pubkey, session: { remote, relays, pubkey, client: Buffer.from(key).toString('hex') } }
}

export async function resume(pool, session) {
  const { remote, client, relays, pubkey } = session
  if (![remote, client, pubkey].every(s => hex.test(s))) throw Error('Invalid session')
  const signer = BunkerSigner.fromBunker(Buffer.from(client, 'hex'),
    { pubkey: remote, relays: secureRelays(signerRoutes(relays)), secret: null }, { pool, timeout: 90000 })
  if (await signer.getPublicKey() !== pubkey) throw Error('Account changed')
  return { signer, pubkey, session }
}

// A valid signature alone does not establish that the signer returned what we requested.
export async function approve({ signer, pubkey }, template) {
  const expected = getEventHash({ ...template, pubkey })
  const event = await signer.signEvent(template)
  const clean = JSON.parse(JSON.stringify(event))
  if (clean.pubkey !== pubkey || clean.id !== expected || !verifyEvent(clean))
    throw Error('Signer response did not match request')
  return clean
}

export function note(action, row, text) {
  if (!['compose', 'reply', 'react'].includes(action)) throw Error('Unsupported action')
  const reaction = action === 'react'
  const content = reaction ? '🧡' : text.trim()
  if (!content || content.length > 64000) throw Error('Invalid note')
  const tags = []
  if (action !== 'compose') {
    if (!hex.test(row.id) || !hex.test(row.author)) throw Error('Invalid note reference')
    if (reaction) {
      tags.push(['e', row.id], ['k', String(row.kind)])
    } else if (row.kind !== 1) {
      const comment = row.kind === 1111 || row.kind === 1244
      const root = comment ? row.root : row.id
      const address = comment ? row.rootAddress : row.address
      const author = comment ? (row.rootAuthor || address?.split(':')[1]) : row.author
      const kind = comment ? row.rootKind : String(row.kind)
      if (!hex.test(author) || !/^\d+$/.test(kind)) throw Error('Invalid comment scope')
      if (address && address.startsWith(kind + ':' + author + ':')) tags.push(['A', address, ''])
      else if (hex.test(root)) tags.push(['E', root, '', author])
      else throw Error('Missing root')
      tags.push(['K', kind], ['P', author])
      if (row.address) tags.push(['a', row.address, ''])
      tags.push(['e', row.id, '', row.author], ['k', String(row.kind)], ['p', row.author])
      return { kind: 1111, created_at: now(), tags, content }
    } else {
      const root = row.root && row.root !== row.id ? row.root : row.id
      if (!hex.test(root)) throw Error('Invalid root')
      tags.push(['e', root, '', 'root'])
      if (root !== row.id) tags.push(['e', row.id, '', 'reply', row.author])
    }
    tags.push(['p', row.author])
  }
  return { kind: reaction ? 7 : 1, created_at: now(), tags, content }
}
