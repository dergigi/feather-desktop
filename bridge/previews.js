import { createInterface } from 'node:readline'
import { fetchPage, webMetadata } from './preview.js'
import { podcastMetadata } from './podcasts.js'

// Only public links and podcast references cross this pipe. The media worker
// owns the queue and cache. No credentials or rendered HTML are involved.
const running = new Map()
const input = createInterface({ input: process.stdin })
input.on('close', () => process.exit(0))
input.on('line', async line => {
  const { key, reference } = JSON.parse(line)
  if (!reference) return running.get(key)?.abort()
  const controller = new AbortController()
  running.set(key, controller)
  const guid = reference.id?.startsWith('podcast:')
  const signal = AbortSignal.any([controller.signal, AbortSignal.timeout(guid ? 24000 : 12000)])
  let metadata
  try {
    metadata = guid ? await podcastMetadata(reference, signal)
      : await webMetadata(await fetchPage(reference.url, { signal }), reference.id ? reference : null, signal)
    signal.throwIfAborted()
  } catch { metadata = null }
  running.delete(key)
  process.stdout.write(JSON.stringify({ key, metadata }) + '\n')
})
