// Feather's NIP-13 policy from ProofOfWork.kt (MIT, Gigi).
import { hash } from 'node:crypto'
import { once } from 'node:events'
import { isMainThread, parentPort, Worker, workerData } from 'node:worker_threads'
import { getEventHash, serializeEvent } from 'nostr-tools/pure'
import { getPow } from 'nostr-tools/nip13'

const targets = new Map([[1, 21], [20, 21], [1111, 21], [7, 12]])

function search(event, bits) {
  const nonce = ['nonce', '1', String(bits)]
  event.tags.push(nonce)
  // Serialize once per digit width. Only the decimal counter changes between
  // attempts. Use byte offsets because earlier tags can contain Unicode.
  const marker = Buffer.from('["nonce","')
  for (;;) {
    const bytes = Buffer.from(serializeEvent(event))
    const offset = bytes.lastIndexOf(marker)
    if (offset < 0) throw Error('Missing nonce')
    const start = offset + marker.length
    const end = start + nonce[1].length
    for (;;) {
      const digest = hash('sha256', bytes, 'buffer')
      if (Math.clz32(digest.readUInt32BE(0)) >= bits)
        return bytes.toString('ascii', start, end)
      let digit = end - 1
      while (digit >= start && bytes[digit] === 57) bytes[digit--] = 48
      if (digit < start) break
      bytes[digit]++
    }
    nonce[1] += '0'
  }
}

if (!isMainThread && workerData?.task === 'feather-pow') {
  parentPort.postMessage(search(workerData.event, workerData.bits))
}

// Four social actions can make progress together, but share one CPU worker
// with the composer. Don't let a cancelled or failed search stall its successor.
let available = Promise.resolve()
export function mine(template, pubkey, signal) {
  const result = available.then(() => mineOne(template, pubkey, signal))
  available = result.then(() => {}, () => {})
  return result
}

async function mineOne(template, pubkey, signal) {
  const bits = targets.get(template.kind)
  if (!bits) return template
  signal?.throwIfAborted()
  if (template.id || template.sig || template.tags.some(tag => tag[0] === 'nonce'))
    throw Error('Expected an unsigned template without a nonce')

  // Only public event fields cross the thread boundary.
  const { kind, created_at, tags, content } = template
  const event = { kind, created_at, tags, content, pubkey }
  const worker = new Worker(new URL(import.meta.url), {
    workerData: { task: 'feather-pow', event, bits }, execArgv: []
  })
  try {
    const [nonce] = await once(worker, 'message', { signal })
    signal?.throwIfAborted()
    const mined = { ...template, tags: [...tags, ['nonce', nonce, String(bits)]] }
    // Recompute the exact ID that approve() will require from the signer.
    if (getPow(getEventHash({ ...mined, pubkey })) < bits) throw Error('Invalid proof of work')
    return mined
  } finally {
    await worker.terminate()
  }
}
