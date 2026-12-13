import { createHash, randomUUID } from 'node:crypto'
import { mkdirSync } from 'node:fs'
import { homedir } from 'node:os'
import { join } from 'node:path'
import { DatabaseSync } from 'node:sqlite'
import { displayDestination, invoice, lookup, pay } from './wallet.js'
import { resolveRecipients } from './splits.js'

const digest = value => createHash('sha256').update(value).digest('hex')
function stop(publicMessage) { throw Object.assign(Error(), { publicMessage }) }

// Only store enough to distinguish repeat requests and verify an uncertain payment.
function open(account, wallet) {
  const dir = join(process.env.XDG_DATA_HOME || join(homedir(), '.local/share'), 'feather-desktop', 'payments')
  mkdirSync(dir, { recursive: true, mode: 0o700 })
  const file = join(dir, digest(account.pubkey + wallet.pubkey) + '.sqlite')
  const mask = process.umask(0o077)
  try {
    const db = new DatabaseSync(file)
    db.exec(`PRAGMA synchronous=FULL;
      CREATE TABLE IF NOT EXISTS batches (
        id INTEGER PRIMARY KEY, note TEXT NOT NULL, sats TEXT NOT NULL,
        message TEXT NOT NULL, total INTEGER NOT NULL);
      CREATE INDEX IF NOT EXISTS notes ON batches(note);
      CREATE TABLE IF NOT EXISTS shares (
        hash TEXT PRIMARY KEY, batch INTEGER NOT NULL, recipient TEXT NOT NULL,
        sats TEXT NOT NULL, paid INTEGER NOT NULL DEFAULT 0, UNIQUE(batch,recipient));`)
    return db
  } finally { process.umask(mask) }
}

export function history(account, wallet) {
  if (!wallet) return {}
  let db
  try {
    db = open(account, wallet)
    const recent = db.prepare(`SELECT b.note,b.sats FROM batches b
      WHERE total=(SELECT count(*) FROM shares WHERE batch=b.id AND paid=1)
      ORDER BY b.id DESC LIMIT 500`).all()
    const pending = db.prepare(`SELECT note, shares.sats,hash FROM shares
      JOIN batches ON batch=batches.id WHERE paid=0 ORDER BY batches.id`).all()
    return { amounts: [...new Set(recent.map(r => r.sats))].slice(0, 8),
      paid: recent.map(r => r.note), pending }
  } catch { return { unavailable: true } }
  finally { db?.close() }
}

export async function checkPayment(pool, account, wallet, hash) {
  const db = open(account, wallet)
  try {
    const share = db.prepare('SELECT sats FROM shares WHERE hash=? AND paid=0').get(hash)
    if (!share || !await lookup(pool, wallet, hash, share.sats)) return false
    db.prepare('UPDATE shares SET paid=1 WHERE hash=?').run(hash)
    return true
  } finally { db.close() }
}

function latest(db, note) {
  const batch = db.prepare('SELECT * FROM batches WHERE note=? ORDER BY id DESC LIMIT 1').get(note)
  if (!batch) return { id: 0, done: [] }
  const done = db.prepare('SELECT * FROM shares WHERE batch=?').all(batch.id)
  if (done.some(s => !s.paid)) stop('Payment unconfirmed. Press W and check the payment in Wallet.')
  return { ...batch, done }
}

export async function reviewZap(pool, account, wallet, row, { sats, comment }, routes) {
  if (typeof sats !== 'string' || !/^[1-9]\d{0,15}$/.test(sats) || BigInt(sats) > 2100000000000000n ||
      typeof comment !== 'string' || [...comment].length > 280) stop('Check the amount and message.')
  comment = comment.trimEnd()
  const message = digest(comment)
  const db = open(account, wallet)
  let last
  try { last = latest(db, row.id) } finally { db.close() }
  const same = sats === last.sats && message === last.message
  const partial = last.id && last.total > last.done.length
  if (partial && !same) stop('Finish the split with its original amount and message first.')
  if (!partial && same) stop('You already sent this zap.')
  const recipients = await resolveRecipients(pool, row, sats, routes)
  const done = partial ? last.done : []
  if (partial && (last.total !== recipients.length ||
      done.some(s => !recipients.some(r => r.pubkey === s.recipient && r.sats === s.sats))))
    stop('The split has changed. Check your wallet.')
  const remaining = recipients.filter(r => !done.some(s => s.recipient === r.pubkey))
  if (!remaining.length || recipients.reduce((sum, r) => sum + BigInt(r.sats), 0n) !== BigInt(sats))
    stop('Invalid zap split.')
  for (const r of remaining) r.destination = displayDestination(r)
  const due = String(remaining.reduce((sum, r) => sum + BigInt(r.sats), 0n))
  return { due, token: randomUUID(), row, routes, recipients: remaining, total: recipients.length,
    previous: last.id, batch: partial ? last.id : 0, completed: done.length, sats, comment, message }
}

// Commit the hash before contacting NWC. A concurrent window must review again.
function reserve(db, plan, recipient, hash) {
  db.exec('BEGIN IMMEDIATE')
  try {
    const current = latest(db, plan.row.id)
    if (current.id !== (plan.batch || plan.previous) || (plan.batch && current.done.length !== plan.completed))
      stop('Payment status changed. Review the zap again.')
    if (!plan.batch) plan.batch = db.prepare('INSERT INTO batches(note,sats,message,total) VALUES(?,?,?,?)')
      .run(plan.row.id, plan.sats, plan.message, plan.total).lastInsertRowid
    db.prepare('INSERT INTO shares(hash,batch,recipient,sats) VALUES(?,?,?,?)')
      .run(hash, plan.batch, recipient.pubkey, recipient.sats)
    db.exec('COMMIT')
  } catch (error) {
    db.exec('ROLLBACK')
    throw error
  }
}

export async function sendZap(pool, account, wallet, plan) {
  const db = open(account, wallet)
  try {
    // Verify every invoice before paying the first share.
    const bills = []
    for (const recipient of plan.recipients) {
      const row = { ...plan.row, recipient: recipient.pubkey, lud16: recipient.lud16, lud06: recipient.lud06 }
      bills.push(await invoice(account, row, recipient.sats, plan.comment, plan.routes))
    }
    for (const [index, bill] of bills.entries()) {
      if (bill.expiresAt <= Math.floor(Date.now()/1000)) stop('Invoice expired. Review the remaining shares again.')
      let reserved = false
      try {
        await pay(pool, wallet, bill, () => {
          reserve(db, plan, plan.recipients[index], bill.paymentHash)
          reserved = true
        })
        db.prepare('UPDATE shares SET paid=1 WHERE hash=?').run(bill.paymentHash)
        plan.completed++
      } catch {
        if (!reserved) stop('Could not start this payment. Review the zap again.')
        stop('Payment unconfirmed. Press W and check the payment in Wallet.')
      }
    }
  } catch (error) {
    const progress = plan.total > 1 ? plan.completed + ' of ' + plan.total + ' shares confirmed. ' : ''
    stop(progress + (error.publicMessage || 'Could not verify or record this zap. Check your wallet.'))
  } finally { db.close() }
}
