import { createHash } from 'node:crypto'
import { bech32 } from '@scure/base'
import bolt from 'light-bolt11-decoder'
import { finalizeEvent, getPublicKey, verifyEvent } from 'nostr-tools/pure'
import * as legacy from 'nostr-tools/nip04'
import * as nip44 from 'nostr-tools/nip44'
import { approve, defaults, hex, now, secureRelays } from './signer.js'

const hash = data => createHash('sha256').update(data).digest('hex')
const amount = '21000'

export function parseWallet(uri) {
  if (!uri.startsWith('nostr+walletconnect://')) throw Error('Invalid NWC link')
  const { hostname: pubkey, searchParams, pathname } = new URL(uri)
  if (pathname && pathname !== '/') throw Error('Invalid NWC path')
  const relays = searchParams.getAll('relay')
  const secret = searchParams.get('secret')
  if (!hex.test(pubkey) || !hex.test(secret)) throw Error('Invalid NWC key')
  const key = Buffer.from(secret, 'hex')
  return { pubkey, relays: secureRelays(relays), key, client: getPublicKey(key) }
}

async function json(url) {
  if (url.protocol !== 'https:' || url.username || url.password || url.port ||
      !/^[a-z0-9.-]+\.[a-z]{2,}$/.test(url.hostname) || /\.(local|internal|localhost)$/.test(url.hostname))
    throw Error('Invalid provider URL')
  const response = await fetch(url, { signal: AbortSignal.timeout(10000), redirect: 'error' })
  if (!response.ok) throw Error('Provider unavailable')
  const chunks = []
  let length = 0
  for await (const chunk of response.body) {
    length += chunk.length
    if (length > 65536) throw Error('Response too large')
    chunks.push(chunk)
  }
  return JSON.parse(Buffer.concat(chunks).toString())
}

export function checkInvoice(pr, request) {
  if (typeof pr !== 'string' || pr.length > 8192 || !/^lnbc[0-9]/i.test(pr)) throw Error('Invalid invoice')
  const sections = bolt.decode(pr).sections
  function field(name) {
    const values = sections.filter(t => t.name === name)
    if (values.length !== 1) throw Error('Missing or duplicate invoice field')
    return values[0].value
  }
  if (field('amount') !== amount || field('description_hash') !== hash(request) ||
      !hex.test(field('payment_hash'))) throw Error('Invoice does not match zap')
  return field('payment_hash')
}

export async function invoice(account, row) {
  if (!hex.test(row.id) || !hex.test(row.author) ||
      !/^[a-zA-Z0-9._+-]+@[a-zA-Z0-9.-]+$/.test(row.lud16)) throw Error('Invalid recipient')
  const [name, host] = row.lud16.split('@')
  const endpoint = new URL('https://' + host + '/.well-known/lnurlp/' + encodeURIComponent(name))
  const info = await json(endpoint)
  if (info.allowsNostr !== true || !hex.test(info.nostrPubkey) ||
      !(info.minSendable <= Number(amount) && info.maxSendable >= Number(amount))) throw Error('Unsupported zap')
  const callback = new URL(info.callback)
  const lnurl = bech32.encode('lnurl', bech32.toWords(Buffer.from(endpoint.href)), 2000)
  const event = await approve(account, {
    kind: 9734, created_at: now(), content: '',
    tags: [['relays', ...defaults], ['amount', amount], ['lnurl', lnurl], ['p', row.author], ['e', row.id]]
  })
  const request = JSON.stringify(event)
  callback.searchParams.set('amount', amount)
  callback.searchParams.set('nostr', request)
  callback.searchParams.set('lnurl', lnurl)
  const { pr } = await json(callback)
  return { pr, paymentHash: checkInvoice(pr, request) }
}

export async function pay(pool, wallet, { pr, paymentHash }) {
  const { pubkey, key, relays, client } = wallet
  // Choose one responsive route before sending any payment request.
  const { info, route } = await Promise.any(relays.map(async relay => {
    const info = await pool.get([relay], { kinds: [13194], authors: [pubkey] }, { maxWait: 6000 })
    if (!info || !verifyEvent(info) || info.kind !== 13194 || info.pubkey !== pubkey ||
        !info.content.split(/\s+/).includes('pay_invoice')) throw Error('Wallet unavailable')
    return { info, route: [relay] }
  }))
  const modern = info.tags.some(t => t[0] === 'encryption' && t[1]?.split(' ').includes('nip44_v2'))
  const mode = modern ? 'nip44_v2' : 'nip04'
  const shared = nip44.getConversationKey(key, pubkey)
  const payload = JSON.stringify({ method: 'pay_invoice', params: { invoice: pr } })
  const content = modern ? nip44.encrypt(payload, shared) : await legacy.encrypt(key, pubkey, payload)
  const request = finalizeEvent({
    kind: 23194, created_at: now(), content, tags: [['p', pubkey], ['encryption', mode]]
  }, key)

  // Subscribe before publishing. A timeout is ambiguous, even if the relay never acknowledged.
  const filter = { kinds: [23195], authors: [pubkey], '#e': [request.id], '#p': [client] }
  const answer = new Promise((resolve, reject) => {
    const timer = setTimeout(() => { sub.close(); reject(Error('Check wallet')) }, 60000)
    const sub = pool.subscribe(route, filter, {
      onevent(event) {
        if (!verifyEvent(event) || event.pubkey !== pubkey || event.kind !== 23195 ||
            !event.tags.some(t => t[0] === 'e' && t[1] === request.id) ||
            !event.tags.some(t => t[0] === 'p' && t[1] === client)) return
        clearTimeout(timer)
        sub.close()
        resolve(event)
      }
    })
  })
  await Promise.all([Promise.any(pool.publish(route, request, { maxWait: 10000 })), answer])
  const event = await answer
  const reply = JSON.parse(modern ? nip44.decrypt(event.content, shared) : await legacy.decrypt(key, pubkey, event.content))
  const proof = reply.result?.preimage
  if (reply.result_type !== 'pay_invoice' || reply.error || !hex.test(proof) ||
      hash(Buffer.from(proof, 'hex')) !== paymentHash) throw Error('Check wallet')
}
