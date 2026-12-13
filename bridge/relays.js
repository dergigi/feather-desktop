import { randomBytes } from 'node:crypto'

export const defaults = ['wss://relay.primal.net', 'wss://relay.snort.social', 'wss://offchain.pub']
const candidates = [...defaults, 'wss://relay.minibits.cash', 'wss://nos.lol', 'wss://relay.nsec.app']

export function signerRoutes(relays) {
  return relays.filter(url => !/(^|\.)damus\.io$/i.test(new URL(url).hostname.replace(/\.$/, '')))
}

// A socket opening doesn't mean a relay accepts NIP-46. Require an actual EOSE
// for the same filter as pairing. Each probe uses an unrelated random address.
async function probe(pool, url, signal) {
  const relay = await pool.ensureRelay(url, { connectionTimeout: 6500 })
  signal.throwIfAborted()
  return new Promise((resolve, reject) => {
    const id = randomBytes(32).toString('hex')
    const stop = () => reject(Error('Pairing probe ended'))
    signal.addEventListener('abort', stop, { once: true })
    const sub = relay.subscribe([{ kinds: [24133], '#p': [id], limit: 0 }], {
      // The library synthesizes EOSE on timeout. Our shorter deadline closes the probe first.
      eoseTimeout: 30000,
      oneose() { resolve(url) },
      onclose: stop,
      onevent() {}
    })
    signal.addEventListener('abort', () => { if (!sub.closed) sub.close() }, { once: true })
  })
}

export async function pairingRelays(pool, signal) {
  const available = []
  const controller = new AbortController()
  const cancel = () => controller.abort()
  signal.addEventListener('abort', cancel, { once: true })
  let deadline
  try {
    await new Promise(resolve => {
      deadline = setTimeout(resolve, 7500)
      controller.signal.addEventListener('abort', resolve, { once: true })
      const checks = candidates.map(async url => {
        const ready = await probe(pool, url, controller.signal)
        available.push(ready)
        if (available.length === 3) resolve()
      })
      Promise.allSettled(checks).then(resolve)
    })
    signal.throwIfAborted()
    if (!available.length) throw Error('No pairing relay')
    return available.slice(0, 3)
  } finally {
    clearTimeout(deadline)
    signal.removeEventListener('abort', cancel)
    controller.abort()
    pool.close(candidates.filter(url => !available.slice(0, 3).includes(url)))
  }
}
