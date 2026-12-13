// Public events only. No account session, signer or wallet connection.
import { createInterface } from 'node:readline'
import { inspect, providerKey } from './receipts.js'

const providers = new Map()
const fetching = new Map()
async function provider(url) {
  const known = providers.get(url)
  if (known?.until > Date.now()) return known.key
  if (fetching.has(url)) return fetching.get(url)
  const task = providerKey(url, AbortSignal.timeout(8000)).catch(() => null)
  fetching.set(url, task)
  const key = await task
  fetching.delete(url)
  if (providers.size >= 128) providers.delete(providers.keys().next().value)
  providers.set(url, { key, until: Date.now() + (key ? 3600000 : 60000) })
  return key
}

const input = createInterface({ input: process.stdin })
input.on('close', () => process.exit(0))
input.on('line', async line => {
  const { receipt, target, profile } = JSON.parse(line)
  const reply = { id: receipt.id }
  try {
    const bill = inspect(receipt, target, profile)
    if (await provider(bill.url) === bill.provider) {
      reply.hash = bill.hash
      reply.msats = bill.msats
    }
  } catch { /* An unverifiable receipt contributes nothing. */ }
  process.stdout.write(JSON.stringify(reply) + '\n')
})
