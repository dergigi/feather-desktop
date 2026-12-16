import { createHash, randomUUID } from 'node:crypto'
import { mkdirSync } from 'node:fs'
import { homedir } from 'node:os'
import { join } from 'node:path'
import { DatabaseSync } from 'node:sqlite'
import { displayDestination, invoice, lookup, pay } from './wallet.js'
import { resolveRecipients } from './splits.js'

const digest = value => createHash('sha256').update(value).digest('hex')
const capacity = 512
const full = 'Wallet payment history is full. Check pending payments in Wallet or finish a split first.'
const settledBatches = `SELECT b.id FROM batches b JOIN shares s ON s.batch=b.id
  GROUP BY b.id HAVING count(*)=b.total AND min(s.paid)=1 AND max(s.paid)=1`
function stop(publicMessage, zapFailure) { throw Object.assign(Error(), { publicMessage, zapFailure }) }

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
      CREATE TABLE IF NOT EXISTS pruning (singleton INTEGER PRIMARY KEY CHECK(singleton=1), last_id INTEGER NOT NULL);
      CREATE TABLE IF NOT EXISTS shares (
        hash TEXT PRIMARY KEY, batch INTEGER NOT NULL, recipient TEXT NOT NULL,
        sats TEXT NOT NULL, paid INTEGER NOT NULL DEFAULT 0, UNIQUE(batch,recipient));`)
    return db
  } finally { process.umask(mask) }
}

// Never recycle a batch ID after trimming. An approval from another window
// must still refer to the same payment history it showed the user.
function watermark(db) {
  return db.prepare(`SELECT max(coalesce((SELECT max(id) FROM batches),0),
    coalesce((SELECT last_id FROM pruning),0)) AS id`).get().id
}

function excess(db, incoming = 0) {
  return Math.max(0, db.prepare('SELECT count(*) AS n FROM batches').get().n + incoming - capacity)
}

// Caller holds the write transaction. Only complete batches can leave the
// journal, including every child share. A paid child alone is insufficient.
function prune(db) {
  const count = excess(db)
  if (!count) return 0
  const settled = db.prepare(`${settledBatches} ORDER BY b.id LIMIT ?`).all(count)
  if (!settled.length) return count
  const dropShares = db.prepare('DELETE FROM shares WHERE batch=?')
  const dropBatch = db.prepare('DELETE FROM batches WHERE id=?')
  for (const { id } of settled) {
    dropShares.run(id)
    dropBatch.run(id)
  }
  db.prepare(`INSERT INTO pruning(singleton,last_id) VALUES(1,?)
    ON CONFLICT(singleton) DO UPDATE SET last_id=max(last_id,excluded.last_id)`).run(settled.at(-1).id)
  return count - settled.length
}

export function history(account, wallet) {
  if (!wallet) return {}
  let db
  try {
    db = open(account, wallet)
    // Older versions left the journal unbounded. Keep even an oversized
    // collection of pending payments available for explicit lookup.
    if (excess(db)) {
      db.exec('BEGIN IMMEDIATE')
      prune(db)
      db.exec('COMMIT')
    }
    db.exec('BEGIN')
    const recent = db.prepare(`SELECT note,sats FROM batches WHERE id IN (${settledBatches})
      ORDER BY id DESC LIMIT ?`).all(capacity)
    const pending = db.prepare(`SELECT note, shares.sats,hash FROM shares
      JOIN batches ON batch=batches.id WHERE paid=0 ORDER BY batches.id`).all()
    db.exec('COMMIT')
    return { amounts: [...new Set(recent.map(r => r.sats))].slice(0, 8),
      paid: recent.map(r => r.note), pending }
  } catch { return { unavailable: true } }
  finally { db?.close() }
}

export async function checkPayment(pool, account, wallet, hash, hasZap = () => false) {
  const db = open(account, wallet)
  try {
    const share = db.prepare(`SELECT s.sats,s.batch,b.note FROM shares s
      JOIN batches b ON s.batch=b.id WHERE s.hash=? AND s.paid=0`).get(hash)
    if (!share) return false
    if (hasZap(share.note)) stop('Wait for this zap to finish before checking it.')
    if (!await lookup(pool, wallet, hash, share.sats)) return false
    if (hasZap(share.note)) stop('Wait for this zap to finish before checking it.')
    return db.prepare('UPDATE shares SET paid=1 WHERE hash=? AND batch=?').run(hash, share.batch).changes === 1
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
  let last, reviewedThrough
  try {
    db.exec('BEGIN')
    reviewedThrough = watermark(db)
    last = latest(db, row.id)
    // Let an existing split finish even when no new batch can be admitted.
    const needed = !last.id || last.done.length === last.total ? excess(db, 1) : 0
    if (needed && db.prepare(`SELECT count(*) AS n FROM (${settledBatches})`).get().n < needed) stop(full)
    db.exec('COMMIT')
  } finally { db.close() }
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
  for (const r of remaining) {
    try { r.destination = displayDestination(r) }
    catch (error) {
      stop(error.publicMessage || 'Could not verify the destination.',
        { step: 'Lightning address', recipient: r.pubkey })
    }
  }
  const due = String(remaining.reduce((sum, r) => sum + BigInt(r.sats), 0n))
  return { due, token: randomUUID(), row, routes, recipients: remaining, total: recipients.length,
    previous: last.id, reviewedThrough, batch: partial ? last.id : 0, completed: done.length, sats, comment, message }
}

// Commit the hash before contacting NWC. A concurrent window must review again.
function reserve(db, plan, recipient, hash) {
  db.exec('BEGIN IMMEDIATE')
  try {
    const current = latest(db, plan.row.id)
    // A note with no previous payment could have been paid and evicted
    // since review. If that cannot be ruled out, require a fresh review.
    const retired = db.prepare('SELECT last_id FROM pruning').get()?.last_id || 0
    if (current.id !== (plan.batch || plan.previous) || (plan.batch && current.done.length !== plan.completed)
        || (!current.id && retired > plan.reviewedThrough))
      stop('Payment status changed. Review the zap again.')
    const batch = plan.batch || watermark(db) + 1
    if (!plan.batch) db.prepare('INSERT INTO batches(id,note,sats,message,total) VALUES(?,?,?,?,?)')
      .run(batch, plan.row.id, plan.sats, plan.message, plan.total)
    db.prepare('INSERT INTO shares(hash,batch,recipient,sats) VALUES(?,?,?,?)')
      .run(hash, batch, recipient.pubkey, recipient.sats)
    if (!plan.batch && prune(db)) stop(full)
    db.exec('COMMIT')
    plan.batch = batch
  } catch (error) {
    db.exec('ROLLBACK')
    throw error
  }
}

export async function sendZap(pool, account, wallet, plan) {
  const db = open(account, wallet)
  // Never copy raw responses, invoices or connection strings into errors.
  let zapFailure
  try {
    // Verify every invoice before paying the first share.
    const bills = []
    for (const recipient of plan.recipients) {
      zapFailure = { step: 'invoice', recipient: recipient.pubkey }
      const row = { ...plan.row, recipient: recipient.pubkey, lud16: recipient.lud16, lud06: recipient.lud06 }
      bills.push(await invoice(account, row, recipient.sats, plan.comment, plan.routes))
    }
    for (const [index, bill] of bills.entries()) {
      zapFailure = { step: 'payment', recipient: plan.recipients[index].pubkey }
      if (bill.expiresAt <= Math.floor(Date.now()/1000)) stop('Invoice expired. Review the remaining shares again.')
      let reserved = false, reservationError
      try {
        await pay(pool, wallet, bill, () => {
          // The socket layer intentionally hides errors from its callbacks.
          // Preserve only public messages from our own reservation checks.
          try { reserve(db, plan, plan.recipients[index], bill.paymentHash) }
          catch (error) { reservationError = error.publicMessage; throw error }
          reserved = true
        })
        const marked = db.prepare('UPDATE shares SET paid=1 WHERE hash=? AND batch=?').run(bill.paymentHash, plan.batch)
        if (marked.changes !== 1) throw Error()
        plan.completed++
      } catch {
        if (!reserved) stop(reservationError || 'Could not start this payment. Review the zap again.')
        stop('Payment unconfirmed. Press W and check the payment in Wallet.')
      }
    }
  } catch (error) {
    if (zapFailure) {
      // Retain only bridge filenames and locations. Error messages and paths
      // can contain signed callback URLs, credentials or local usernames.
      const stack = String((error.invoiceDetails ? error.cause : error)?.stack || '')
      const frames = stack.split('\n').flatMap(line => {
        const match = /^\s+at .*[/\\]((?:payments|wallet|main|splits|signer)\.js:\d+:\d+)\)?$/.exec(line)
        return match ? ['  at ' + match[1]] : []
      })
      zapFailure.details = [...(error.invoiceDetails || []), ...frames].join('\n')
    }
    const progress = plan.total > 1 ? plan.completed + ' of ' + plan.total + ' shares confirmed. ' : ''
    stop(progress + (error.publicMessage || 'Could not verify or record this zap. Check your wallet.'), zapFailure)
  } finally { db.close() }
}
