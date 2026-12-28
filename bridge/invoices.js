// Adapted from Feather's ZapWallet direct invoice handling (MIT, Gigi).
import { randomUUID } from 'node:crypto'
import { mkdirSync } from 'node:fs'
import { homedir } from 'node:os'
import { join } from 'node:path'
import { DatabaseSync } from 'node:sqlite'
import { fixedInvoice, lookupFixed, payFixed } from './wallet.js'
import { hex, now } from './signer.js'

// Independent of zap history and presets. A different note or wallet
// connection must not allow the same account to pay this hash twice.
function journal(owner) {
  const dir = join(process.env.XDG_DATA_HOME || join(homedir(), '.local/share'), 'feather-desktop', 'payments')
  mkdirSync(dir, { recursive: true, mode: 0o700 })
  const mask = process.umask(0o077)
  let db
  try {
    db = new DatabaseSync(join(dir, 'invoices-' + owner + '.sqlite'))
    db.exec(`PRAGMA synchronous=FULL;
      CREATE TABLE IF NOT EXISTS invoices (
        hash TEXT PRIMARY KEY, wallet TEXT NOT NULL, msats TEXT NOT NULL,
        paid INTEGER NOT NULL DEFAULT 0)`)
    return db
  } catch (error) {
    db?.close()
    throw error
  } finally { process.umask(mask) }
}

const failed = error => ({ state: 'failed', error })
const unconfirmed = { state: 'uncertain', error: 'Payment unconfirmed. Check status or verify in your wallet.' }

export class Invoices {
  reviews = new Map()
  busy = false

  async handle(request, wallet) {
    const { owner, ticket, action, paymentHash, msats, invoice, token } = request
    if (!wallet || !ticket || !hex.test(owner) || !hex.test(paymentHash) ||
        typeof msats !== 'string' || !/^[1-9][0-9]{0,18}$/.test(msats))
      return failed('Check your wallet connection.')
    let db, reserved = false, working = false
    try {
      db = journal(owner)
      const prior = db.prepare('SELECT * FROM invoices WHERE hash=?').get(paymentHash)
      if (prior?.paid) return { state: 'paid' }
      if (prior && (prior.wallet !== wallet.pubkey || prior.msats !== msats))
        return { state: 'uncertain', error: 'Check the original payment in your wallet.' }
      if (action === 'invoiceStatus') return { state: prior ? 'uncertain' : 'ready' }
      if (prior && action !== 'checkInvoice') return unconfirmed
      if (this.busy) return prior ? unconfirmed : failed('Wait for the current payment to finish.')
      if (action === 'checkInvoice') {
        if (!prior) return failed('No payment to check.')
        working = this.busy = true
        if (!await lookupFixed(wallet, request)) return unconfirmed
      } else {
        const review = this.reviews.get(paymentHash)
        this.reviews.delete(paymentHash)
        let bill
        try { bill = fixedInvoice(request) }
        catch { return failed('Could not verify this invoice. No payment sent.') }
        if (bill.expiresAt <= now()) return failed('Invoice expired. No payment sent.')
        if (action === 'reviewInvoice') {
          const token = randomUUID()
          const expiresAtMs = Math.min(Date.now() + 10000, bill.expiresAt * 1000)
          if (this.reviews.size >= 32) this.reviews.delete(this.reviews.keys().next().value)
          this.reviews.set(paymentHash, { owner, wallet, invoice, token, expiresAtMs, started: performance.now() })
          return { state: 'confirm', token, expiresAtMs }
        }
        if (action !== 'payInvoice' || !review || review.owner !== owner || review.wallet !== wallet ||
            review.invoice !== invoice || review.token !== token || Date.now() >= review.expiresAtMs ||
            performance.now() - review.started < 500 || performance.now() - review.started >= 10000)
          return failed('Review this invoice again. No payment sent.')
        working = this.busy = true
        const confirmed = await payFixed(wallet, request, () => {
          // A committed unique reservation precedes the only socket send.
          // Losing our process or the reply leaves a lookup-only record.
          db.prepare('INSERT INTO invoices(hash,wallet,msats) VALUES(?,?,?)').run(paymentHash, wallet.pubkey, msats)
          reserved = true
        })
        if (!confirmed) return unconfirmed
      }
      db.prepare('UPDATE invoices SET paid=1 WHERE hash=?').run(paymentHash)
      return { state: 'paid' }
    } catch {
      if (reserved || action === 'checkInvoice') return unconfirmed
      if (working) return failed('Could not start payment. Check your wallet.')
      return failed('Could not read payment history.')
    } finally {
      if (working) this.busy = false
      db?.close()
    }
  }
}
