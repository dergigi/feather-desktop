import { createInterface } from 'node:readline'
import { SimplePool } from 'nostr-tools/pool'
import { approve, connect, defaults, invite, note } from './signer.js'
import { parseWallet, invoice, pay } from './wallet.js'

// The Qt parent is the only client. Keep credentials off the command line and out of logs.
const output = data => process.stdout.write(JSON.stringify(data) + '\n')
let account, wallet, pool, pairing, working = false

function reset() {
  pairing?.abort()
  pairing = null
  pool?.destroy()
  pool = null
  account = null
  wallet?.key.fill(0)
  wallet = null
}

async function handle({ action, value, row, outbox }) {
  if (action === 'cancel' && !account) { reset(); return }
  if (action === 'logout') {
    reset()
    return output({ pubkey: '', wallet: false })
  }
  if (action === 'login' || action === 'qr') {
    if (account) throw Error()
    reset()
    pool = new SimplePool()
    const controller = pairing = new AbortController()
    const pair = action === 'qr' ? invite() : null
    if (pair) output({ image: pair.image })
    const timer = setTimeout(() => controller.abort(), 150000)
    try {
      const session = await connect(pool, value, pair, controller.signal)
      if (pairing !== controller) return
      account = session
      output({ pubkey: session.pubkey })
    } catch {
      if (pairing === controller) {
        reset()
        output({ error: 'Could not connect. Check your signer and try again.' })
      }
    } finally { clearTimeout(timer) }
    return
  }
  if (!account) throw Error()
  if (action === 'wallet' || action === 'remove') {
    const next = action === 'wallet' ? parseWallet(value) : null
    wallet?.key.fill(0)
    wallet = next
    return output({ wallet: !!wallet })
  }
  if (action === 'zap') {
    if (!wallet) throw Error()
    const bill = await invoice(account, row)
    try {
      await pay(pool, wallet, bill)
      output({ sent: 'Sent 21 sats' })
    } catch {
      output({ error: 'Payment unconfirmed. Check your wallet before trying again.' })
    }
    return
  }
  const event = await approve(account, note(action, row, value))
  const routes = outbox?.length ? outbox : defaults
  await Promise.any(pool.publish(routes, event, { maxWait: 10000 }))
  output({ sent: action === 'react' ? '🧡' : 'Published' })
}

const input = createInterface({ input: process.stdin })
input.on('close', () => process.exit(0))
input.on('line', async line => {
  const request = JSON.parse(line)
  if (request.action === 'cancel') {
    if (!account) reset()
    return
  }
  if (working) return
  working = true
  try { await handle(request) }
  catch {
    const error = request.action === 'wallet' ? 'Check the NWC connection link.'
      : request.action === 'zap' ? 'Could not verify the zap invoice. Nothing paid.'
      : 'Could not confirm publication. Check your signer and connection.'
    output({ error })
  } finally { working = false }
})
