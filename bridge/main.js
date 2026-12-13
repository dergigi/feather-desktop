import { createInterface } from 'node:readline'
import { pairingRelays, signerRoutes } from './relays.js'
import { keyring } from './keyring.js'
import { SimplePool } from 'nostr-tools/pool'
import { approve, connect, defaults, invite, note, resume } from './signer.js'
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

async function handle({ action, value, row, outbox, remember }) {
  if (action === 'resume') {
    try {
      const session = await keyring('lookup')
      pool = new SimplePool({ maxWaitForConnection: 15000 })
      account = await resume(pool, session)
      if (session.wallet) wallet = parseWallet(session.wallet)
      return output({ pubkey: account.pubkey, wallet: !!wallet, remembered: true })
    } catch {
      reset()
      return output({ error: 'Could not reconnect. Open your signer and pair again.' })
    }
  }
  if (action === 'cancel' && !account) { reset(); return }
  if (action === 'logout') {
    if (remember) {
      try { await keyring('clear') }
      catch { return output({ error: 'Unlock your keyring to remove the saved connection.' }) }
    }
    reset()
    return output({ pubkey: '', wallet: false, remembered: false })
  }
  if (action === 'login' || action === 'qr') {
    if (account) throw Error()
    reset()
    pool = new SimplePool({ maxWaitForConnection: 15000 })
    const controller = pairing = new AbortController()
    let timer
    try {
      const pair = action === 'qr' ? invite(await pairingRelays(pool, controller.signal)) : null
      if (pairing !== controller) return
      if (pair) output({ image: pair.image })
      timer = setTimeout(() => controller.abort(), 600000)
      const cancelled = new Promise((_, reject) => {
        controller.signal.addEventListener('abort', () => reject(controller.signal.reason), { once: true })
      })
      const session = await Promise.race([connect(pool, value, pair, controller.signal), cancelled])
      if (pairing !== controller) return
      account = session
      const saved = remember && await keyring('store', session.session).catch(() => false)
      output({ pubkey: session.pubkey, remembered: !!saved, temporary: remember && !saved })
    } catch (err) {
      if (pairing === controller) {
        const error = controller.signal.aborted ? 'Pairing expired. Start a new connection.'
          : err.message === 'No pairing relay' ? 'No pairing relay answered. Check your connection and try again.'
          : err.message?.includes('timeout') ? 'The signer did not answer. Check for an approval request.'
          : 'Could not connect. Check your signer and relays.'
        reset()
        output({ error })
      }
    } finally { clearTimeout(timer) }
    return
  }
  if (!account) throw Error()
  if (action === 'wallet' || action === 'remove') {
    const next = action === 'wallet' ? parseWallet(value) : null
    if (remember) {
      const session = { ...account.session, wallet: next ? value : null }
      try { await keyring('store', session) }
      catch { return output({ error: 'Unlock your keyring to change the wallet.' }) }
      account.session = session
    }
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
  const preferred = signerRoutes(outbox || [])
  const routes = preferred.length ? preferred : defaults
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
