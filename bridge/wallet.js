// Adapted from Feather's NwcWallet, WalletConnection and ZapWallet (MIT, Gigi).
import { createHash, randomUUID } from 'node:crypto'
import { lookup as resolve } from 'node:dns/promises'
import { get } from 'node:https'
import { BlockList } from 'node:net'
import { secp256k1 } from '@noble/curves/secp256k1.js'
import { bech32 } from '@scure/base'
import { finalizeEvent, getPublicKey, verifyEvent } from 'nostr-tools/pure'
import * as legacy from 'nostr-tools/nip04'
import * as nip44 from 'nostr-tools/nip44'
import { approve, hex, now } from './signer.js'
import { defaults, signerRoutes } from './relays.js'

const hash = data => createHash('sha256').update(data).digest('hex')
const hex32 = value => typeof value === 'string' && /^[a-f0-9]{64}$/i.test(value)
function requireValid(condition) {
  if (!condition) throw Error('Invalid wallet data')
}

function msats(sats) {
  requireValid(typeof sats === 'string' && /^[1-9][0-9]{0,15}$/.test(sats) && BigInt(sats) <= 2100000000000000n)
  return BigInt(sats) * 1000n
}

// Keep JSON integer tokens exact, including balances beyond Number.MAX_SAFE_INTEGER.
function parse(text) {
  return JSON.parse(text, (_, value, context) =>
    typeof value === 'number' ? context.source : value)
}

function integer(value) {
  requireValid(typeof value === 'string' && /^(0|[1-9][0-9]{0,19})$/.test(value))
  return BigInt(value)
}

function routes(urls) {
  const valid = []
  for (const raw of urls) {
    if (typeof raw !== 'string' || raw.length > 2048 || !/^wss:\/\//i.test(raw) || /[\s\\#]/.test(raw)) continue
    const url = URL.parse(raw)
    if (!url?.hostname || url.username || url.password || url.port === '0') continue
    valid.push(url.href)
  }
  return signerRoutes([...new Set(valid)])
}

export function parseWallet(uri) {
  requireValid(typeof uri === 'string' && uri.length <= 8192)
  const input = uri.trim()
  requireValid(/^nostr\+?walletconnect:\/\/[a-f0-9]{64}\/?\?/i.test(input) && !/[\s#]/.test(input))
  const { hostname, searchParams } = new URL(input)
  const pubkey = hostname.toLowerCase()
  const secrets = searchParams.getAll('secret')
  const relays = routes(searchParams.getAll('relay')).slice(0, 3)
  requireValid(relays.length && secrets.length === 1 && hex32(secrets[0]) &&
    secp256k1.utils.isValidPublicKey(Buffer.from('02' + pubkey, 'hex')))
  const key = Buffer.from(secrets[0], 'hex')
  return { pubkey, relays, key, client: getPublicKey(key) }
}

// Both the profile and LNURL callback are untrusted. Resolve the host once
// inside the TLS connection's lookup and allow only public network addresses.
const blocked = new BlockList()
for (const [network, bits] of [
  ['0.0.0.0', 8], ['10.0.0.0', 8], ['100.64.0.0', 10], ['127.0.0.0', 8], ['169.254.0.0', 16],
  ['172.16.0.0', 12], ['192.0.0.0', 24], ['192.0.2.0', 24], ['192.88.99.0', 24], ['192.168.0.0', 16],
  ['198.18.0.0', 15], ['198.51.100.0', 24], ['203.0.113.0', 24], ['224.0.0.0', 3]
]) blocked.addSubnet(network, bits)
const globalV6 = new BlockList()
globalV6.addSubnet('2000::', 3, 'ipv6')
blocked.addSubnet('2001::', 23, 'ipv6')
blocked.addSubnet('2001:db8::', 32, 'ipv6')
blocked.addSubnet('2002::', 16, 'ipv6')

function publicLookup(host, options, done) {
  resolve(host, { all: true, family: options.family || 0 }).then(records => {
    const safe = records.filter(({ address, family }) => family === 4 ? !blocked.check(address)
      : globalV6.check(address, 'ipv6') && !blocked.check(address, 'ipv6'))
    if (!safe.length) return done(Error('Unsafe payment endpoint'))
    if (options.all) done(null, safe)
    else done(null, safe[0].address, safe[0].family)
  }, done)
}

function endpoint(raw) {
  requireValid(typeof raw === 'string' && raw.length <= 4096 && /^https:\/\//i.test(raw) && !/[\s\\#]/.test(raw))
  const url = new URL(raw)
  requireValid(!url.username && !url.password && !url.port && url.hostname.length <= 253 &&
    /^(?:[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?\.)+[a-z]{2,63}$/.test(url.hostname) &&
    !/\.(local|internal|localhost|onion|invalid|test)$/.test(url.hostname))
  return url
}

const lightningAddress = /^[a-z0-9._+-]{1,128}@[a-z0-9.-]+$/i
export function destination({ lud16, lud06 }) {
  const address = lud16?.trim()
  if (address && lightningAddress.test(address)) {
    const [name, host] = address.split('@')
    requireValid(name !== '.' && name !== '..')
    return endpoint('https://' + host + '/.well-known/lnurlp/' + encodeURIComponent(name))
  }
  const input = lud06?.trim() || address
  requireValid(typeof input === 'string')
  const { prefix, words } = bech32.decode(input, 8192)
  requireValid(prefix === 'lnurl')
  return endpoint(new TextDecoder('utf-8', { fatal: true }).decode(bech32.fromWords(words)))
}

export function displayDestination(row) {
  try {
    const url = destination(row)
    const address = row.lud16?.trim()
    return address && lightningAddress.test(address) ? address.split('@')[0] + '@' + url.hostname : url.href
  } catch {
    const publicMessage = 'This recipient has an invalid Lightning address.'
    throw Object.assign(Error(publicMessage), { publicMessage })
  }
}

async function json(url, signal = AbortSignal.timeout(15000), limit = 131072) {
  // Never forward signed zap requests or LNURL tokens to a redirect target.
  const response = await new Promise((resolve, reject) => {
    get(url, { agent: false, lookup: publicLookup, signal,
      headers: { Accept: 'application/json' } }, resolve).on('error', reject)
  })
  if (response.statusCode !== 200) {
    response.destroy()
    throw Error('Provider unavailable')
  }
  const chunks = []
  let length = 0
  for await (const chunk of response) {
    length += chunk.length
    requireValid(length <= limit)
    chunks.push(chunk)
  }
  const result = parse(Buffer.concat(chunks).toString())
  requireValid(result && result.status !== 'ERROR')
  return result
}

export async function providerKey(url, signal) {
  const deadline = AbortSignal.timeout(8000)
  const abort = signal ? AbortSignal.any([signal, deadline]) : deadline
  abort.throwIfAborted()
  const info = await json(endpoint(url), abort, 65536)
  abort.throwIfAborted()
  requireValid(info.allowsNostr === true && hex32(info.nostrPubkey))
  return info.nostrPubkey.toLowerCase()
}

// Only a direct invoice can omit the zap description commitment. No value
// supplied in a zap request or JSON message can select this path.
const direct = Symbol('direct invoice')
function signedInvoice(pr, requestHash, check = {}) {
  check.reason = 'The provider returned an invalid Lightning invoice.'
  requireValid(typeof pr === 'string' && pr.length <= 8192)
  check.reason = 'Invalid invoice encoding or checksum.'
  const { prefix, words } = bech32.decode(pr, 8192)
  check.reason = 'Expected a mainnet invoice with an exact amount.'
  const hrp = /^lnbc([1-9][0-9]{0,19})([munp]?)$/.exec(prefix)
  // Compare integer pico-bitcoins to avoid rounding even sub-msat invoices.
  const factors = { '': 1000000000000n, m: 1000000000n, u: 1000000n, n: 1000n, p: 1n }
  requireValid(hrp && words.length >= 111)
  const pico = BigInt(hrp[1]) * factors[hrp[2]]
  requireValid(pico % 10n === 0n && pico <= 21000000000000000000n)
  const body = words.slice(0, -104)
  const signature = bech32.fromWords(words.slice(-104))
  const number = digits => digits.reduce((n, d) => n * 32 + d, 0)
  const timestamp = number(body.slice(0, 7))
  check.reason = 'The invoice has malformed or duplicate fields.'
  const fields = new Map()
  for (let i = 7; i < body.length;) {
    requireValid(i + 3 <= body.length)
    const type = body[i], length = body[i + 1] * 32 + body[i + 2]
    i += 3
    requireValid(i + length <= body.length)
    if ([1, 6, 13, 16, 19, 23].includes(type)) {
      requireValid(!fields.has(type))
      fields.set(type, body.slice(i, i + length))
    }
    i += length
  }
  function bytes(type, size) {
    const data = Buffer.from(bech32.fromWords(fields.get(type)))
    requireValid(data.length === size)
    return data
  }
  check.reason = 'The invoice has a missing or invalid payment hash.'
  const paymentHash = bytes(1, 32).toString('hex')
  check.reason = 'The invoice has a missing or invalid payment secret.'
  bytes(16, 32) // BOLT 11 payment secret
  if (requestHash === direct) {
    requireValid(fields.has(13) !== fields.has(23))
    if (fields.has(13)) new TextDecoder('utf-8', { fatal: true }).decode(bech32.fromWords(fields.get(13)))
    else bytes(23, 32)
  } else {
    check.reason = 'The invoice has a missing or invalid description hash.'
    requireValid(!fields.has(13) && fields.has(23))
    const description = bytes(23, 32).toString('hex')
    check.received = description.slice(0, 12)
    check.reason = description === check.metadataHash
      ? 'The invoice references LNURL metadata instead of this zap.'
      : 'The invoice description hash does not match this zap.'
    requireValid(description === requestHash)
  }
  check.reason = 'The invoice has an invalid timestamp or expiry.'
  const expiry = fields.has(6) ? number(fields.get(6)) : 3600
  const expiresAt = timestamp + expiry
  requireValid(timestamp <= now() + 300 && expiry > 0 && Number.isSafeInteger(expiresAt))

  // BOLT 11 signs the HRP and the 5-bit data padded to a whole byte. Noble
  // expects the recovery byte first, while invoices append it to r and s.
  check.reason = 'Could not verify the invoice signature.'
  const padded = body.concat(Array((8 - body.length % 8) % 8).fill(0))
  const data = bech32.fromWords(padded).slice(0, Math.ceil(body.length * 5 / 8))
  const message = Buffer.concat([Buffer.from(prefix), data])
  const compact = signature.slice(0, 64)
  requireValid(signature[64] <= 3)
  const payee = fields.has(19) ? bytes(19, 33)
    : secp256k1.recoverPublicKey(Uint8Array.of(signature[64], ...compact), message, { prehash: true })
  requireValid(secp256k1.verify(compact, message, payee, { prehash: true, lowS: fields.has(19) }))
  return { paymentHash, expiresAt, msats: String(pico / 10n) }
}

// A historical receipt can outlive its invoice. Keep the amount and expiry
// requirements for outgoing payments in a separate, mandatory check.
export function receiptInvoice(pr, description) {
  return signedInvoice(pr, hash(description))
}

function decodeInvoice(pr, requestHash, sats, check = {}) {
  const bill = signedInvoice(pr, requestHash, check)
  check.reason = 'The invoice amount does not match the requested ' + sats + ' sats.'
  requireValid(bill.msats === String(msats(sats)))
  check.reason = 'The Lightning invoice expired.'
  requireValid(bill.expiresAt > now())
  return bill
}

export function checkInvoice(pr, request, sats) {
  return decodeInvoice(pr, hash(request), sats).paymentHash
}

export async function invoice(account, row, sats, comment = '', relays = []) {
  const amount = msats(sats)
  const recipient = row.recipient ?? row.author
  requireValid(hex.test(recipient) && hex.test(row.author) && hex.test(row.id) &&
    Number.isInteger(row.kind) && row.kind > 0 && row.kind <= 65535)
  const message = comment.trimEnd()
  requireValid([...message].length <= 280 && !/nsec1|(?:nostr\+?walletconnect|bunker|nostrconnect):\/\//i.test(message))
  const provider = destination(row)
  const info = await json(provider)
  requireValid(info.tag === 'payRequest' && info.allowsNostr === true && hex32(info.nostrPubkey) &&
    integer(info.minSendable) <= amount && integer(info.maxSendable) >= amount)
  const callback = endpoint(info.callback)
  const lnurl = bech32.encode('lnurl', bech32.toWords(Buffer.from(provider.href)), 8192)
  // Only the public receipt hints change. Recipient lookup and NWC use
  // separate routes. Review verified the original event before invoicing.
  const app = row.kind === 32267 || (row.kind === 1111 &&
    row.original.tags.find(tag => tag[0] === 'K')?.[1] === '32267')
  const receiptRelays = routes([...(app ? ['wss://relay.zapstore.dev'] : []), ...relays, ...defaults])
  const tags = [['p', recipient], ['e', row.id], ['k', String(row.kind)], ['amount', String(amount)],
    ['lnurl', lnurl], ['relays', ...receiptRelays.slice(0, 6)]]
  if (row.address && row.kind >= 30000 && row.kind < 40000) {
    requireValid(row.address.startsWith(row.kind + ':' + row.author + ':') && row.address.length <= 2200)
    tags.push(['a', row.address])
  }
  const event = await approve(account, { kind: 9734, created_at: now(), content: message, tags })
  const request = JSON.stringify(event)
  const requestHash = hash(request)
  callback.searchParams.set('amount', String(amount))
  callback.searchParams.set('nostr', request)
  callback.searchParams.set('lnurl', lnurl)
  const check = { reason: 'Could not fetch an invoice from the Lightning provider.',
    metadataHash: typeof info.metadata === 'string' ? hash(info.metadata) : null }
  try {
    const { pr } = await json(callback)
    return { pr, requestHash, sats, ...decodeInvoice(pr, requestHash, sats, check) }
  } catch (error) {
    const publicMessage = check.reason + ' No payment sent for this share.'
    const details = ['Callback host: ' + callback.hostname, 'Share: ' + sats + ' sats',
      'Expected description hash prefix: ' + requestHash.slice(0, 12)]
    if (check.received) details.push('Received description hash prefix: ' + check.received)
    throw Object.assign(Error(publicMessage), { publicMessage, invoiceDetails: details, cause: error })
  }
}

// Dedicated sockets isolate the wallet's connection key and relay auth from
// the account's relay pool. Only capability discovery races multiple routes.
function connect(wallet, url, method, sockets) {
  const { pubkey, key } = wallet
  const socket = new WebSocket(url)
  sockets.push(socket)
  const id = randomUUID()
  const subscribe = JSON.stringify(['REQ', id, { kinds: [13194], authors: [pubkey], limit: 1 }])
  return new Promise((resolve, reject) => {
    let authId, count = 0
    const fail = () => {
      clearTimeout(timer)
      reject(Error('Wallet relay unavailable'))
    }
    const timer = setTimeout(fail, 15000)
    socket.onopen = () => socket.send(subscribe)
    socket.onerror = fail
    socket.onclose = fail
    socket.onmessage = ({ data }) => {
      if (++count > 64 || typeof data !== 'string' || data.length > 131072) return fail()
      try {
        const [type, ref, event] = JSON.parse(data)
        if (type === 'AUTH' && !authId && typeof ref === 'string' && ref.length && ref.length <= 1024) {
          const auth = finalizeEvent({ kind: 22242, created_at: now(), content: '',
            tags: [['relay', url], ['challenge', ref]] }, key)
          authId = auth.id
          socket.send(JSON.stringify(['AUTH', auth]))
        } else if (type === 'OK' && authId && ref === authId) {
          if (event !== true) return fail()
          socket.send(subscribe)
        } else if (type === 'EVENT' && ref === id && event.kind === 13194 &&
            event.pubkey === pubkey && verifyEvent(event) && event.created_at <= now() + 300) {
          if (!event.content.split(/\s+/).includes(method)) return fail()
          const encryption = event.tags.filter(t => t[0] === 'encryption')
          const modes = encryption.flatMap(t => t.slice(1).join(' ').split(/\s+/))
          const modern = modes.includes('nip44_v2')
          if (encryption.length && !modern && !modes.includes('nip04')) return fail()
          socket.send(JSON.stringify(['CLOSE', id]))
          clearTimeout(timer)
          resolve({ socket, modern })
        }
      } catch { fail() }
    }
  })
}

function response(socket, wallet, request, method, beforeSend) {
  const id = randomUUID()
  const filter = { kinds: [23195], authors: [wallet.pubkey], '#e': [request.id], '#p': [wallet.client] }
  const matches = (event, name, value) => {
    const tags = event.tags.filter(tag => tag[0] === name)
    return tags.length === 1 && tags[0][1] === value
  }
  return new Promise((resolve, reject) => {
    let count = 0
    const fail = () => { clearTimeout(timer); reject(Error('Wallet response unconfirmed')) }
    const timer = setTimeout(fail, method === 'pay_invoice' ? 90000 : 20000)
    socket.onclose = socket.onerror = fail
    socket.onmessage = ({ data }) => {
      if (++count > 128 || typeof data !== 'string' || data.length > 131072) return fail()
      try {
        const [type, ref, event] = JSON.parse(data)
        if ((type === 'CLOSED' && ref === id) || (type === 'OK' && ref === request.id && event === false))
          return fail()
        if (type !== 'EVENT' || ref !== id || event.kind !== 23195 || event.pubkey !== wallet.pubkey ||
            !verifyEvent(event) || !matches(event, 'e', request.id) || !matches(event, 'p', wallet.client)) return
        clearTimeout(timer)
        resolve(event)
      } catch { fail() }
    }
    try {
      requireValid(socket.readyState === WebSocket.OPEN)
      socket.send(JSON.stringify(['REQ', id, filter]))
      // This is the only request publication. Neither a disconnect nor a
      // missing acknowledgement is evidence that the payment failed.
      beforeSend?.()
      socket.send(JSON.stringify(['EVENT', request]))
    } catch { fail() }
  })
}

async function rpc(wallet, method, params, { expiresAt = Infinity, beforeSend, signal } = {}) {
  signal?.throwIfAborted()
  const { key, pubkey, relays } = wallet
  const sockets = []
  const close = () => { for (const socket of sockets) socket.close() }
  signal?.addEventListener('abort', close, { once: true })
  let shared
  try {
    const { socket, modern } = await Promise.any(relays.map(url => connect(wallet, url, method, sockets)))
    signal?.throwIfAborted()
    for (const other of sockets) if (other !== socket) other.close()
    const plain = JSON.stringify({ method, params })
    if (modern) shared = nip44.getConversationKey(key, pubkey)
    const content = modern ? nip44.encrypt(plain, shared) : await legacy.encrypt(key, pubkey, plain)
    signal?.throwIfAborted()
    const created_at = now()
    const expiration = Math.min(created_at + 90, expiresAt)
    requireValid(expiration > created_at)
    const tags = [['p', pubkey], ['expiration', String(expiration)], ['encryption', modern ? 'nip44_v2' : 'nip04']]
    const request = finalizeEvent({ kind: 23194, created_at, tags, content }, key)
    const event = await response(socket, wallet, request, method, beforeSend)
    const reply = parse(modern ? nip44.decrypt(event.content, shared) : await legacy.decrypt(key, pubkey, event.content))
    requireValid(reply.result_type === method && reply.error == null && reply.result && typeof reply.result === 'object')
    return reply.result
  } finally {
    shared?.fill(0)
    signal?.removeEventListener('abort', close)
    close()
  }
}

function proof(result, paymentHash) {
  return hex32(result.preimage) && hash(Buffer.from(result.preimage, 'hex')) === paymentHash
}

export function fixedInvoice({ invoice, msats, paymentHash }) {
  const bill = signedInvoice(invoice, direct)
  requireValid(bill.paymentHash === paymentHash && bill.msats === msats)
  return bill
}

export async function payFixed(wallet, request, beforeSend) {
  const bill = fixedInvoice(request)
  const result = await rpc(wallet, 'pay_invoice', { invoice: request.invoice }, {
    expiresAt: bill.expiresAt,
    beforeSend: () => {
      requireValid(bill.expiresAt > now())
      beforeSend()
      requireValid(bill.expiresAt > now())
    }
  })
  return proof(result, bill.paymentHash)
}

export async function lookupFixed(wallet, { paymentHash, msats }) {
  const result = await rpc(wallet, 'lookup_invoice', { payment_hash: paymentHash })
  if ((result.type != null && result.type !== 'outgoing') ||
      (result.state && result.state !== 'settled')) return false
  if (result.preimage) return proof(result, paymentHash)
  // Older wallets may omit state and preimage. Only accept a correlated
  // signed settlement for this exact payment and amount.
  if (result.payment_hash?.toLowerCase() !== paymentHash || integer(result.amount) !== BigInt(msats)) return false
  if (result.state === 'settled') return true
  const settled = integer(result.settled_at)
  return settled > 0n && settled <= BigInt(now() + 300)
}

export async function pay(_pool, wallet, { pr, paymentHash, requestHash, sats }, beforeSend) {
  const invoice = decodeInvoice(pr, requestHash, sats)
  requireValid(invoice.paymentHash === paymentHash)
  const result = await rpc(wallet, 'pay_invoice', { invoice: pr }, { expiresAt: invoice.expiresAt, beforeSend })
  requireValid(proof(result, paymentHash))
  return true
}

export async function lookup(_pool, wallet, paymentHash, sats) {
  requireValid(hex.test(paymentHash))
  const amount = msats(sats)
  const result = await rpc(wallet, 'lookup_invoice', { payment_hash: paymentHash })
  if (result.type !== 'outgoing' || result.payment_hash?.toLowerCase() !== paymentHash ||
      integer(result.amount) !== amount || !proof(result, paymentHash)) return false
  if (result.state != null && result.state !== 'settled') return false
  if (result.settled_at == null) return result.state === 'settled'
  const settled = integer(result.settled_at)
  return settled > 0n && settled <= BigInt(now() + 300)
}

// Only metadata reads are cancellable. Closing the wallet sheet never
// cancels a payment or changes the evidence required to confirm it.
export async function details(wallet, signal, onName) {
  const read = method => rpc(wallet, method, {}, { signal })
  const info = await read('get_info')
  const name = typeof info.alias === 'string'
    ? info.alias.replace(/[\p{Cc}\p{Cf}]/gu, '').trim().slice(0, 80) : ''
  let balanceSats = null
  if (Array.isArray(info.methods) && info.methods.includes('get_balance')) {
    onName?.(name)
    try {
      const result = await read('get_balance')
      balanceSats = String(integer(result.balance) / 1000n)
    } catch { /* The wallet may grant payments without balance access. */ }
  }
  return { name, balanceSats }
}
