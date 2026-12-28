import { randomUUID } from 'node:crypto'
import { Actions } from './actions.js'
import { createInterface } from 'node:readline'
import { pairingRelays, signerRoutes } from './relays.js'
import { vote, verifyOpen, voteRelays } from './polls.js'
import { editList, unlockList, privateInterests } from './lists.js'
import { mine } from './pow.js'
import { setTimeout as delay } from 'node:timers/promises'
import { readSettings, saveChanges, syncSettings } from './settings.js'
import { serverList } from './blossom.js'
import { compose, uploadAttachments } from './composer.js'
import { keyring } from './keyring.js'
import { SimplePool } from 'nostr-tools/pool'
import { approve, connect, defaults, hex, invite, note, now, postDeletion, resume } from './signer.js'
import { checkPayment, history, reviewZap, sendZap } from './payments.js'
import { previewSplit, recipients } from './splits.js'
import { parseWallet, details } from './wallet.js'
import { Invoices } from './invoices.js'

// The Qt parent is the only client. Keep credentials off the command line and out of logs.
const output = data => process.stdout.write(JSON.stringify(data) + '\n')
let pendingSettings, syncing = false, settingsRevision = 0

// Coalesce quick filter changes while Amber is handling an earlier request.
// A settings reply is independent of the foreground editor or wallet sheet.
async function updateSettings({ owner, local, changes, revision, outbox, action }) {
  if (!account || owner !== account.pubkey) return
  if (action === 'localSettings') {
    try { output({ owner, revision, settings: readSettings(account, local) }) }
    catch { output({ owner, revision, settings: local }) }
    return
  }
  if (!changes && pendingSettings) return
  const edits = changes ? { ...pendingSettings?.changes, ...changes } : null
  settingsRevision++
  let savedVersion
  try {
    if (changes) savedVersion = saveChanges(account, local, changes)
  } catch {
    pendingSettings = null
    return output({ owner, revision, settings: { ...local, ...changes, warning: 'Could not save your settings on this device.' } })
  }
  pendingSettings = { local, changes: edits, revision, outbox, session: account, savedVersion }
  if (syncing) return
  syncing = true
  try {
    while (pendingSettings) {
      const current = pendingSettings
      const version = settingsRevision
      const active = () => current.session === account && version === settingsRevision
      if (current.changes) await delay(550)
      if (!active()) continue
      let settings
      try {
        const preferred = signerRoutes(current.outbox || [])
        settings = await syncSettings({ ...current, account, pool, active,
          routes: preferred.length ? preferred : defaults })
      } catch {
        settings = { ...current.local, ...current.changes, warning: 'Could not sync settings. Open Settings to retry.' }
      }
      if (!active()) continue
      pendingSettings = null
      output({ owner: account.pubkey, revision: current.revision, settings })
    }
  } finally { syncing = false }
}

let plan, account, wallet, pool, pairing, upload, editing, working = false
let actions = new Actions(), changingSession = false
// Bind one-tap payments to the current wallet connection. A queued
// shortcut from an earlier connection cannot spend from its replacement.
const invoices = new Invoices()
let quickGrant = null
function walletState() {
  invoices.reviews.clear()
  quickGrant = wallet && process.env.OMARCHY_LOOK_SCREENSHOT === undefined ? randomUUID() : null
  return { wallet: !!wallet, quickGrant, history: history(account, wallet) }
}
const waitForZaps = 'Wait for pending zaps to finish.'

// A slow balance query must not monopolize the foreground action slot.
// Bind every reply to the open sheet and the exact wallet that started it.
let walletRead
function stopWalletRead() {
  walletRead?.abort()
  walletRead = null
}

async function readWallet({ owner, ticket }) {
  if (!ticket || !owner || account?.pubkey !== owner) return
  stopWalletRead()
  const session = account, connection = wallet
  const job = walletRead = new AbortController()
  const reply = data => {
    if (walletRead === job && account === session && wallet === connection)
      output({ walletInfo: { owner, ticket, ...data } })
  }
  try {
    if (!connection || changingSession || actions.paying) return reply({ done: true })
    reply({ history: history(session, connection) })
    const info = await details(connection, job.signal, name => reply({ name }))
    reply({ ...info, done: true })
  } catch {
    // Metadata permissions are optional. Keep the payment journal usable.
    reply({ done: true })
  } finally {
    if (walletRead === job) walletRead = null
  }
}

// One active list operation. Carry verified versions across consecutive edits
// until the reader thread catches up. Never keep decrypted tags here.
let listJob, winners = {}
function mergeList(known, event) {
  if (!event || !account || event.pubkey !== account.pubkey ||
      ![3, 10000, 10002, 10015, 30000].includes(event.kind)) return
  const old = known[event.kind]
  if (!old || event.created_at > old.created_at || (event.created_at === old.created_at && event.id < old.id))
    known[event.kind] = event
}

function cancelList() {
  listJob?.abort()
  listJob = null
  editing = null
}

async function changeEntry({ owner, ticket, value }) {
  const reply = data => output({ listEdit: { owner, ticket, ...data } })
  if (!account || owner !== account.pubkey || !ticket) return reply({ error: 'Account changed.' })
  if (editing) return reply({ wait: true })
  const { kind, tag, target, add, allowCreate, known } = value
  if (kind !== 3 && kind !== 10000) return reply({ error: 'Invalid list.' })
  const controller = listJob = new AbortController()
  editing = known
  for (const event of Object.values(winners)) mergeList(known, event)
  try {
    const result = await editList({ pool, account, kind, tag, target, add, allowCreate, known,
      signal: controller.signal,
      onDiscovered(event) {
        if (listJob !== controller || !event) return
        mergeList(winners, event)
        if (known[event.kind]?.id !== event.id) reply({ discovered: event })
        mergeList(known, event)
      }
    })
    if (listJob !== controller) return
    mergeList(winners, result.event)
    reply(result)
  } catch (error) {
    if (listJob === controller)
      reply({ error: error?.publicMessage || 'Could not confirm the change. Check your signer and relays.' })
  } finally {
    if (listJob === controller) cancelList()
  }
}

function reset() {
  invoices.reviews.clear()
  stopWalletRead()
  cancelList()
  winners = {}
  pendingSettings = null
  settingsRevision++
  plan = null
  pairing?.abort()
  pairing = null
  quickGrant = null
  actions.close()
  actions = new Actions()
  account?.signer.close()
  pool?.destroy()
  pool = null
  account = null
  wallet?.key.fill(0)
  wallet = null
}

async function rememberInterests(event, tags) {
  if (event?.kind !== 10015 || event.pubkey !== account.pubkey) return false
  const interests = event.content ? { id: event.id, tags: privateInterests(tags) } : null
  const session = { ...account.session, interests }
  if (!await keyring('store', session).catch(() => false)) return false
  account.session = session
  return true
}

async function handle(request) {
  const { action, value, row, outbox, remember } = request
  if (action === 'resume') {
    const controller = pairing = new AbortController()
    try {
      const cancelled = new Promise((_, reject) => {
        controller.signal.addEventListener('abort', () => reject(controller.signal.reason), { once: true })
      })
      const session = await Promise.race([keyring('lookup'), cancelled])
      if (pairing !== controller) return
      pool = new SimplePool({ maxWaitForConnection: 15000 })
      const restored = await Promise.race([resume(pool, session), cancelled])
      if (pairing !== controller) return
      account = restored
      const interests = session.interests?.id && {
        id: session.interests.id, tags: privateInterests(session.interests.tags)
      }
      if (session.wallet) {
        try { wallet = parseWallet(session.wallet) }
        catch {
          return output({ pubkey: account.pubkey, wallet: false, remembered: true, interests,
            sent: 'Reconnect your wallet with W.' })
        }
      }
      return output({ pubkey: account.pubkey, remembered: true, interests, ...walletState() })
    } catch {
      if (pairing !== controller) return
      reset()
      return output({ error: 'Could not reconnect. Open your signer and pair again.' })
    }
  }
  if (action === 'logout') {
    cancelList()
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
    controller.remember = remember === true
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
      const saved = controller.remember && await keyring('store', session.session).catch(() => false)
      output({ pubkey: session.pubkey, remembered: !!saved, temporary: controller.remember && !saved })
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
  if (action === 'unlockList') {
    const privateTags = await unlockList({ account, event: value })
    const saved = remember && await rememberInterests(value, privateTags)
    return output({ unlocked: value.id, privateTags: value.kind === 10015 ? privateInterests(privateTags) : privateTags,
      sent: saved ? 'Hashtags saved in your keyring' : 'List unlocked for this session' })
  }
  if (action === 'editList') {
    if (editing) return output({ error: 'Another list is syncing. Try again shortly.' })
    const { kind, tag, target, add, allowCreate, known } = value
    editing = known
    for (const event of Object.values(winners)) mergeList(known, event)
    try {
      const result = await editList({ pool, account, kind, tag, target, add, allowCreate, known })
      if (result.missing) return output({ missing: true })
      const { event, privateTags } = result
      mergeList(winners, event)
      if (remember && kind === 10015 && account.session.interests && account.session.interests.id === known?.[10015]?.id)
        await rememberInterests(event, privateTags)
      return output({ event, unlocked: event?.id, privateTags: kind === 10015 && privateTags
        ? privateInterests(privateTags) : privateTags, sent: 'List updated' })
    } finally { editing = null }
  }
  if (action === 'wallet' || action === 'remove') {
    const next = action === 'wallet' ? parseWallet(value) : null
    if (remember) {
      const session = { ...account.session, wallet: next ? value : null }
      try { await keyring('store', session) }
      catch { return output({ error: 'Unlock your keyring to change the wallet.' }) }
      account.session = session
    }
    stopWalletRead()
    wallet?.key.fill(0)
    plan = null
    wallet = next
    return output(walletState())
  }
  if (action === 'details') {
    return output({ details: await details(wallet), history: history(account, wallet) })
  }
  if (action === 'checkPayment') {
    const confirmed = await checkPayment(pool, account, wallet, value, id => actions.hasZap(id))
    return output({ checked: confirmed, history: history(account, wallet) })
  }
  if (action === 'reviewZap') {
    plan = null
    if (!wallet) throw Error()
    if (actions.hasZap(row.id)) return output({ error: waitForZaps })
    const preferred = signerRoutes(outbox || [])
    const routes = preferred.length ? preferred : defaults
    plan = await reviewZap(pool, account, wallet, row, value, routes)
    const { token, recipients, completed, due } = plan
    return output({ review: { token, recipients, completed, due } })
  }
  // Legacy clients wait for a single response in their foreground sheet.
  if (action === 'zap') {
    if (actions.paying) return output({ error: waitForZaps })
    const approved = takeReview(request)
    await sendZap(pool, account, wallet, approved)
    return output({ sent: 'Zap confirmed · ' + approved.sats + ' sats', history: history(account, wallet) })
  }
  if (action === 'uploadDraft') {
    if (request.owner !== account.pubkey) return output({ error: 'Account changed.' })
    upload = new AbortController()
    const preferred = signerRoutes(outbox || [])
    await uploadAttachments({ pool, account, outbox: preferred.length ? preferred : defaults,
      preferredServer: request.preferredServer,
      attachments: request.attachments, picture: request.picture, remaining: request.remaining, output, signal: upload.signal })
    return output({ uploaded: true })
  }
  if (action === 'compose' || action === 'reply') upload = new AbortController()
  output(await publish(request, account, pool, upload?.signal))
}

function takeReview({ row, value }) {
  if (!wallet || !plan || plan.token !== value || row.id !== plan.row.id || actions.hasZap(row.id))
    throw Error('Review required')
  const approved = plan
  plan = null
  return approved
}

async function publish(request, account, pool, signal) {
  const { action, durable = false, value, row, outbox, choices, attachments = [], picture = false, proofOfWork = true } = request
  const preferred = signerRoutes(outbox || [])
  let routes = preferred.length ? preferred : defaults
  const composing = action === 'compose' || action === 'reply'
  let template
  if (composing) {
    template = await compose({ pool, account, action, row, value, outbox: routes,
      preferredServer: request.preferredServer, attachments, gifs: request.gifs, picture, output, signal })
  } else if (action === 'vote') {
    template = vote(row, choices)
    routes = signerRoutes(voteRelays(row, routes))
  } else {
    template = note(action, row, value, account.pubkey, routes[0])
  }
  signal?.throwIfAborted()
  if (proofOfWork && [1, 7, 20, 1111].includes(template.kind)) {
    if (composing) output({ progress: { stage: 'mining' } })
    template = await mine(template, account.pubkey, signal)
    signal?.throwIfAborted()
    if (composing) output({ progress: { stage: 'signing' } })
  }
  const event = await approve(account, template, signal)
  signal?.throwIfAborted()
  // Only a desktop build that owns the durable journal may take over
  // publication. Older running clients still use the synchronous path.
  if (durable === true && ['compose', 'reply', 'react', 'repost', 'undoReaction', 'undoRepost'].includes(action))
    return { delivery: event }
  if (action === 'vote') verifyOpen(row)
  await Promise.any(pool.publish(routes, event, { maxWait: 10000 }))
  const sent = { react: value, vote: 'Voted', repost: 'Reposted', undoRepost: 'Repost removed',
    undoReaction: 'Reaction removed' }
  return { sent: sent[action] || 'Published', event }
}

// A quick zap is always a new preset payment following the signed post.
// Fetch a signed profile instead of accepting an address from the UI.
async function quickPlan(pool, account, wallet, request) {
  const sats = request.quickSats ?? '21'
  if (!['21', '42', '69', '210', '420', '2100', '9001'].includes(sats))
    throw Object.assign(Error(), { publicMessage: 'Review this amount before paying.' })
  const { id, author, kind, address, original } = request.row
  const row = { id, author, kind, address, original }
  const shares = recipients(row, sats)
  if (author === account.pubkey || shares.some(r => r.pubkey === account.pubkey))
    throw Object.assign(Error(), { publicMessage: 'Review the zap recipients first.' })
  const routes = signerRoutes(request.outbox || [])
  const payment = await reviewZap(pool, account, wallet, row, { sats, comment: '' },
    routes.length ? routes : defaults)
  if (payment.previous || payment.due !== sats || payment.recipients.length !== shares.length ||
      shares.some((share, i) => share.pubkey !== payment.recipients[i].pubkey || share.sats !== payment.recipients[i].sats))
    throw Object.assign(Error(), { publicMessage: 'Review this zap before paying again.' })
  return payment
}

// Results are addressed to the originating action, never whichever editor
// is visible now. A reviewed zap is consumed once, before entering the queue.
function submitAction(request) {
  const { ticket, owner, action, row } = request
  const send = data => output({ actionResult: { ticket, owner, ...data } })
  if (!account || changingSession || owner !== account.pubkey || !ticket || !hex.test(row?.id))
    return send({ error: 'Account changed. Review the action again.' })
  const session = account, connection = pool, paymentWallet = wallet
  const zap = action === 'zap'
  const quick = zap && request.quickGrant !== undefined
  let approved
  if (quick) {
    if (!paymentWallet || !quickGrant || request.quickGrant !== quickGrant || request.value !== undefined ||
        actions.hasZap(row.id)) return send({ error: 'Review the zap again.' })
  } else if (zap) {
    try { approved = takeReview(request) }
    catch { return send({ error: 'Review the zap again.' }) }
  }
  const accepted = actions.submit(action, row.id, async signal => {
    try {
      if (zap) {
        if (quick) approved = await quickPlan(connection, session, paymentWallet, request)
        signal.throwIfAborted()
        await sendZap(connection, session, paymentWallet, approved)
        if (!signal.aborted) send({ sent: 'Zap confirmed · ' + approved.sats + ' sats', history: history(session, paymentWallet) })
      } else {
        const result = await publish(request, session, connection, signal)
        if (!signal.aborted) send(result)
      }
    } catch (error) {
      if (signal.aborted) return
      send({ error: error?.publicMessage || (zap ? 'Could not confirm the zap. Check your wallet.'
          : action === 'vote' ? 'Vote unconfirmed. Check the poll and your signer.'
          : 'Could not confirm the action. Check your signer.'),
        zapFailure: zap ? error?.zapFailure : undefined,
        history: zap ? history(session, paymentWallet) : undefined })
    }
  })
  if (!accepted) send(zap ? { error: waitForZaps } : { full: true })
}

// Only sign the reviewed NIP-56 account report. Qt stores the verified
// event before publication and reuses it if a relay acknowledgement is lost.
async function signReport({ owner, target, reason, content }) {
  const session = account
  const allowed = ['spam', 'impersonation', 'nudity', 'profanity', 'malware', 'illegal', 'other']
  if (!session || owner !== session.pubkey || target === owner || typeof target !== 'string'
      || !hex.test(target) || !allowed.includes(reason) || typeof content !== 'string'
      || content.length > (reason === 'other' && content.startsWith('AI slop\n\n') ? 1009 : 1000)
      || /nsec1[a-z0-9]{58}|(?:bunker|nostr\+walletconnect|nostrconnect):\/\//i.test(content))
    throw Error('Invalid report')
  const event = await approve(session, { kind: 1984, created_at: now(), tags: [['p', target, reason]], content })
  if (account === session) output({ report: { owner, target, event } })
}

// The bridge signs only the reviewed issue. The desktop saves the returned
// event before handing it to the two-connection relay publisher.
let pendingApproval
async function signIssue(request) {
  const { owner, ticket, repository, relay, title, type, content, created } = request
  const session = account
  const maintainer = typeof repository === 'string' && repository.split(':')[1]
  if (!session || owner !== session.pubkey || !ticket || !['bug', 'feature', 'crash'].includes(type)
      || !maintainer || !hex.test(maintainer) || !repository.startsWith('30617:')
      || !repository.slice(71).trim() || typeof relay !== 'string' || !relay.startsWith('wss://')
      || !signerRoutes([relay]).length || typeof title !== 'string' || !title.trim() || title.length > 160
      || typeof content !== 'string' || !content.trim() || Buffer.byteLength(content) > 55000
      || !Number.isSafeInteger(created) || Math.abs(created - now()) > 60
      || /(?:nsec|ncryptsec|nbunksec)1[a-z0-9]{20,}|(?:bunker|nostr\+?walletconnect|nostrconnect):\/\//i.test(title + '\n' + content))
    throw Error('Invalid issue')
  const tags = [['a', repository, relay], ['p', maintainer], ['subject', title],
    ['t', type === 'feature' ? 'enhancement' : 'bug'], ['client', 'Feather Desktop']]
  if (type === 'crash') tags.push(['t', 'crash'])
  const event = await approve(session, { kind: 1621, created_at: created, tags, content }, request.controller.signal)
  if (pendingApproval === request && session === account) output({ issue: { ticket, event } })
}

async function signDeletion(request) {
  const { ticket, owner, original, created } = request
  const session = account
  if (!ticket || !session || session.pubkey !== owner) throw Error('Invalid session')
  const event = await approve(session, postDeletion(original, owner, created), request.controller.signal)
  if (pendingApproval === request && session === account) output({ deletion: { ticket, event } })
}

const input = createInterface({ input: process.stdin })
input.on('close', () => process.exit(0))
input.on('line', async line => {
  const request = JSON.parse(line)
  if (request.action === 'previewSplit') {
    const { ticket, owner, row } = request
    let recipients = []
    try { recipients = previewSplit(row) } catch { /* Invalid signed split. */ }
    return output({ splitPreview: { ticket, owner, id: row?.id, recipients } })
  }
  if (['reviewInvoice', 'payInvoice', 'checkInvoice', 'invoiceStatus'].includes(request.action)) {
    const { ticket, owner, paymentHash } = request
    const connected = !changingSession && account?.pubkey === owner &&
      process.env.OMARCHY_LOOK_SCREENSHOT === undefined && !request.background
    const result = await invoices.handle(request, connected ? wallet : null)
    return output({ invoiceResult: { ticket, owner, paymentHash, ...result } })
  }
  if (request.action === 'walletInfo') return readWallet(request)
  if (request.action === 'stopWalletInfo') return stopWalletRead()
  if (request.action === 'validateWalletQr') {
    // Parsing is local. Never replace the active wallet, persist a link, or
    // echo its secret back to the UI during the scan.
    let valid = false
    try {
      const decoded = parseWallet(request.value)
      decoded.key.fill(0)
      valid = true
    } catch {}
    return output({ walletQr: request.ticket, valid })
  }
  if (request.background === true) return submitAction(request)
  if (request.action === 'uploadServers') {
    const { owner, ticket, outbox } = request
    if (!account || owner !== account.pubkey || changingSession) return
    const session = account
    let uploadServers = []
    try { uploadServers = await serverList(pool, owner, outbox) } catch { /* No usable list. */ }
    if (account === session) output({ owner, ticket, uploadServers })
    return
  }
  if (request.action === 'settings' || request.action === 'localSettings') return updateSettings(request)
  if (request.action === 'rememberPairing') {
    if (!account && pairing && 'remember' in pairing) pairing.remember = request.remember === true
    return
  }
  if (request.action === 'cancel') {
    if (!account) reset()
    return
  }
  if (request.action === 'cancelUpload') { upload?.abort(); return }
  if (request.action === 'changeEntry') return changeEntry(request)
  // A relay may deliver a newer list while the signer is showing its approval prompt.
  if (request.action === 'listSnapshot') {
    if (editing) for (const event of Object.values(request.value)) mergeList(editing, event)
    return
  }
  if (request.action === 'cancelIssue' || request.action === 'cancelDeletion') {
    if (pendingApproval && pendingApproval.ticket === request.ticket) {
      pendingApproval.controller.abort()
      pendingApproval = null
      working = false
    }
    return
  }
  if (request.action === 'signIssue' || request.action === 'signDeletion') {
    const type = request.action === 'signIssue' ? 'issue' : 'deletion'
    const { ticket } = request
    if (working) return output({ [type]: { ticket, error: 'Signer busy. Try again.' } })
    request.controller = new AbortController()
    pendingApproval = request
    working = true
    try {
      if (type === 'issue') await signIssue(request)
      else await signDeletion(request)
    }
    catch {
      if (pendingApproval === request)
        output({ [type]: { ticket, error: `Could not verify the signed ${type}. Check your signer and try again.` } })
    } finally {
      if (pendingApproval === request) {
        pendingApproval = null
        working = false
      }
    }
    return
  }
  if (request.action === 'signReport') {
    const { owner, target } = request
    if (working) return output({ report: { owner, target, error: 'Signer busy. Try again.' } })
    working = true
    try { await signReport(request) }
    catch { output({ report: { owner, target, error: 'Could not verify the signed report. Check your signer and try again.' } }) }
    finally { working = false }
    return
  }
  if (working) return
  const changing = ['logout', 'wallet', 'remove', 'login', 'resume', 'qr'].includes(request.action)
  if (changing && invoices.busy) return output({ error: 'Wait for the invoice payment to finish.' })
  if (changing && actions.paying) return output({ error: waitForZaps })
  changingSession = changing
  working = true
  try { await handle(request) }
  catch (err) {
    const error = upload?.signal.aborted ? 'Upload cancelled.'
      : err.publicMessage || (request.action === 'editList' || request.action === 'unlockList'
      ? 'Could not confirm the list. Check your signer and relays.'
      : request.action === 'wallet' ? 'Check the NWC connection link.'
      : request.action === 'details' ? 'Could not read wallet details. Check your NWC permissions.'
      : request.action === 'checkPayment' ? 'Payment unconfirmed. Check your wallet.'
      : request.action === 'reviewZap' ? 'Could not verify the zap recipients.'
      : request.action === 'zap' ? 'Could not confirm the zap. Check your wallet.'
      : request.action === 'uploadDraft' ? 'Could not upload files. Check your signer and connection.'
      : 'Could not confirm publication. Check your signer and connection.')
    const attachmentFailed = request.action === 'uploadDraft' && !upload?.signal.aborted && err.attachmentFailed === true
    output({ error, attachmentFailed: attachmentFailed || undefined, zapFailure: request.action === 'reviewZap' ? err.zapFailure : undefined,
      history: wallet && ['zap','reviewZap','checkPayment'].includes(request.action)
      ? history(account, wallet) : undefined })
  } finally { upload = null; working = false; changingSession = false }
})
