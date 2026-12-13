// Adapted from Feather's ZapSplits.kt (MIT, Gigi).
import { lookup } from 'node:dns/promises'
import { BlockList } from 'node:net'
import { verifyEvent } from 'nostr-tools/pure'
import { normalizeURL } from 'nostr-tools/utils'
import { hex, now, secureRelays } from './signer.js'
import { defaults, signerRoutes } from './relays.js'

function fail(publicMessage, zapFailure) {
  throw Object.assign(Error(publicMessage), { publicMessage, zapFailure })
}

function relayHint(raw) {
  if (typeof raw !== 'string' || raw.length > 2048) return
  const url = URL.parse(raw)
  if (url?.protocol !== 'wss:' || url.username || url.password || url.hash || url.port === '0' ||
      !/^(?:[a-z0-9-]+\.)+[a-z]{2,}$/.test(url.hostname) ||
      /\.(localhost|local|localdomain|internal|lan|home|arpa|onion|invalid|test)$/.test(url.hostname)) return
  return signerRoutes(secureRelays([normalizeURL(url.href)]))[0]
}

// The picker and payment review both start with the signed event. The
// preview needs no Lightning addresses, wallet, or relay connections.
function splitWeights(row) {
  const { kind, id, pubkey, created_at, tags, content, sig } = row.original || {}
  if (!hex.test(pubkey) || row.id !== id || row.author !== pubkey || row.kind !== kind ||
      !verifyEvent({ kind, id, pubkey, created_at, tags, content, sig }))
    fail('Could not verify the original post.')

  const declared = tags.filter(tag => tag[0] === 'zap')
  if (!declared.length) return { pubkey }
  if (declared.length > 64) fail('This post has too many zap recipients.')
  const weighted = declared.some(tag => tag.length > 3)
  const weights = new Map(), hints = new Map()
  let sum = 0n
  for (const tag of declared) {
    const [, key, relay, raw] = tag
    if (typeof key !== 'string' || !hex.test(key) ||
        (tag.length > 3 && (typeof raw !== 'string' || raw.length > 32 || !/^[0-9]+(\.[0-9]+)?$/.test(raw))))
      fail('This post has an invalid zap split.')
    // Use a common fixed-point scale so decimal weights never pass through floats.
    const [whole, fraction = ''] = (raw ?? '0').split('.')
    const weight = weighted ? BigInt(whole + fraction.padEnd(30, '0')) : 1n
    if (weight === 0n) continue
    weights.set(key, (weights.get(key) || 0n) + weight)
    sum += weight
    const hint = relayHint(relay)
    if (hint) {
      if (!hints.has(key)) hints.set(key, new Set())
      hints.get(key).add(hint)
    }
  }
  if (!sum) fail('This post has no positive zap weights.')

  return { weights, hints, sum }
}

export function previewSplit(row) {
  const { weights, sum } = splitWeights(row)
  if (!weights) return []
  return Array.from(weights, ([pubkey, weight]) => {
    // Match Android's HALF_UP at one decimal place without binary floats.
    const tenths = (weight * 2000n + sum) / (2n * sum)
    const fraction = tenths % 10n
    const percentage = String(tenths / 10n) + (fraction ? '.' + fraction : '') + '%'
    return { pubkey, percentage }
  })
}

function split(row, sats) {
  if (!['string', 'number', 'bigint'].includes(typeof sats) ||
      !/^[1-9][0-9]{0,15}$/.test(String(sats)) || BigInt(sats) > 2100000000000000n)
    fail('Enter a positive whole number of sats.')
  const total = BigInt(sats)
  const { pubkey, weights, hints, sum } = splitWeights(row)
  if (!weights) return { shares: [{ pubkey, sats: String(total) }], hints: new Map() }

  // Stable sort preserves original tag order when remainders tie.
  const parts = Array.from(weights, ([key, weight]) => ({
    key, sats: total * weight / sum, remainder: total * weight % sum
  }))
  const left = total - parts.reduce((n, part) => n + part.sats, 0n)
  const ranked = [...parts].sort((a, b) => a.remainder > b.remainder ? -1 : a.remainder < b.remainder ? 1 : 0)
  for (let i = 0; i < Number(left); i++) ranked[i].sats++
  const shares = parts.map(({ key, sats }) => {
    if (!sats) fail('Increase the zap amount so every recipient gets at least one sat.')
    const relay = hints.get(key)?.values().next().value
    return { pubkey: key, sats: String(sats), ...(relay ? { relay } : {}) }
  })
  return { shares, hints, declared: true }
}

export function recipients(row, sats) {
  return split(row, sats).shares
}

const excluded = new BlockList()
for (const [prefix, bits] of [
  ['0.0.0.0', 8], ['10.0.0.0', 8], ['100.64.0.0', 10], ['127.0.0.0', 8],
  ['169.254.0.0', 16], ['172.16.0.0', 12], ['192.168.0.0', 16], ['198.18.0.0', 15],
  ['224.0.0.0', 3]
]) excluded.addSubnet(prefix, bits)
const globalV6 = new BlockList()
globalV6.addSubnet('2000::', 3, 'ipv6')

async function publicRelay(url) {
  const results = await lookup(new URL(url).hostname, { all: true })
  return results.length && results.every(({ address, family }) =>
    family === 6 ? globalV6.check(address, 'ipv6') : !excluded.check(address))
}

function lightning(data) {
  const lud16 = typeof data?.lud16 === 'string' ? data.lud16.trim() : ''
  const lud06 = typeof data?.lud06 === 'string' ? data.lud06.trim() : ''
  if (lud16 || lud06) return { lud16, lud06 }
}

async function profiles(pool, routes) {
  const latest = new Map()
  await Promise.all([...routes].map(async ([url, authors]) => {
    // Each subscription installs its own onabort handler in nostr-tools.
    const abort = AbortSignal.timeout(12000)
    const timeout = new Promise(resolve => abort.addEventListener('abort', () => resolve([]), { once: true }))
    const request = async () => {
      if (!await publicRelay(url) || abort.aborted) return []
      return pool.querySync([url], { kinds: [0], authors: [...authors], limit: authors.size },
        { maxWait: 8000, abort })
    }
    const events = await Promise.race([request(), timeout]).catch(() => [])
    for (const event of events) {
      if (event.kind !== 0 || !authors.has(event.pubkey) || !Number.isSafeInteger(event.created_at) ||
          event.created_at < 0 || event.created_at > now() + 600 || !verifyEvent(event)) continue
      const old = latest.get(event.pubkey)
      if (!old || event.created_at > old.created_at || (event.created_at === old.created_at && event.id < old.id))
        latest.set(event.pubkey, event)
    }
  }))
  return latest
}

export async function resolveRecipients(pool, row, sats, outbox = []) {
  const { shares, hints, declared } = split(row, sats)
  const single = !declared && lightning(row)
  if (single) return [{ ...shares[0], ...single }]

  // Query normal read routes for everyone. A relay named by a split receives
  // only the profile keys for which the author explicitly supplied that hint.
  const routes = new Map()
  for (const raw of [...outbox.slice(0, 8), ...defaults]) {
    const url = relayHint(raw)
    if (url) routes.set(url, new Set(shares.map(share => share.pubkey)))
  }
  for (const [key, relays] of hints) {
    for (const url of relays) {
      if (!routes.has(url) && routes.size < 16) routes.set(url, new Set())
      routes.get(url)?.add(key)
    }
  }
  const latest = await profiles(pool, routes)
  return shares.map(share => {
    const context = { step: 'recipient profile', recipient: share.pubkey }
    const profile = latest.get(share.pubkey)
    if (!profile || profile.content.length > 32768 || profile.tags.length > 5000 ||
        profile.tags.some(([name, value]) => name === 'expiration' && !(Number(value) > now())))
      fail('Could not load a current profile for every zap recipient.', context)
    let metadata
    try { metadata = JSON.parse(profile.content) } catch { /* malformed metadata */ }
    if (!metadata || typeof metadata !== 'object' || Array.isArray(metadata))
      fail('Could not read a zap recipient’s profile.', context)
    const data = lightning(metadata)
    if (!data) {
      // Only a valid, signed profile with no address can confirm this case.
      if ([metadata.lud16, metadata.lud06].some(v => v != null && typeof v !== 'string'))
        fail('This recipient has an invalid Lightning address.', context)
      const name = [metadata.display_name, metadata.name].find(v => typeof v === 'string' && v.trim())
      fail('A zap recipient has no Lightning address.',
        { ...context, missingAddress: true, name: name?.slice(0, 162) })
    }
    return { ...share, ...data }
  })
}
