// Adapted from Feather's Engagement.kt (MIT, Gigi).
import { createHash } from 'node:crypto'
import { verifyEvent } from 'nostr-tools/pure'
import { destination, receiptInvoice } from './wallet.js'
import { hex, now } from './signer.js'

export { providerKey } from './wallet.js'

function check(valid) {
  if (!valid) throw Error('Invalid zap receipt')
}

// Rebuild from signed fields to avoid trusting a cached verification flag
// after passing an event between the reader, bridge and verification worker.
function signed({ kind, pubkey, id, created_at, tags, content, sig }) {
  const event = { kind, pubkey, id, created_at, tags, content, sig }
  check(Number.isSafeInteger(created_at) && created_at >= 0 && created_at <= now() + 600 &&
    Number.isInteger(kind) && kind >= 0 && kind <= 65535 && hex.test(id) && hex.test(pubkey) &&
    Array.isArray(tags) && tags.length <= 5000 && verifyEvent(event))
  return event
}

function tag(event, name, optional = false) {
  const entries = event.tags.filter(entry => entry[0] === name)
  if (optional && !entries.length) return
  check(entries.length === 1 && typeof entries[0][1] === 'string' && entries[0][1].length > 0)
  return entries[0][1]
}

// Purely local inspection. Only the caller may look up the recipient's
// provider key, which must equal the receipt signer before counting a zap.
export function inspect(receipt, target, profile) {
  const zap = signed(receipt)
  check(zap.kind === 9735)
  const post = signed(target)
  const recipient = tag(zap, 'p')
  check(hex.test(recipient) && tag(zap, 'e') === post.id &&
    (recipient === post.pubkey || post.tags.some(t => t[0] === 'zap' && t[1] === recipient)))

  // The invoice commits to the original request JSON, including whitespace.
  const description = tag(zap, 'description')
  check(description.length <= 65536)
  const request = signed(JSON.parse(description))
  check(request.kind === 9734 && tag(request, 'p') === recipient && tag(request, 'e') === post.id)
  const sender = tag(zap, 'P', true)
  check(sender === undefined || sender === request.pubkey)

  const url = destination(profile).href
  const bill = receiptInvoice(tag(zap, 'bolt11'), description)
  for (const event of [request, zap]) {
    const lnurl = tag(event, 'lnurl', true)
    if (lnurl !== undefined) check(destination({ lud06: lnurl }).href === url)
    const amount = tag(event, 'amount', true)
    if (amount !== undefined) check(amount === bill.msats)
    const address = tag(event, 'a', true)
    if (address !== undefined) {
      const identifier = post.tags.find(t => t[0] === 'd')?.[1] ?? ''
      check(post.kind >= 30000 && post.kind < 40000 && address === post.kind + ':' + post.pubkey + ':' + identifier)
    }
  }
  const preimage = tag(zap, 'preimage', true)
  if (preimage !== undefined) {
    check(/^[a-f0-9]{64}$/i.test(preimage))
    const hash = createHash('sha256').update(Buffer.from(preimage, 'hex')).digest('hex')
    check(hash === bill.paymentHash)
  }
  return { url, provider: zap.pubkey, msats: bill.msats, hash: bill.paymentHash }
}
