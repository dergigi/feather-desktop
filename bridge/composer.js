import { decode } from 'nostr-tools/nip19'
import { fail, serverList, upload } from './blossom.js'
import { hex, note, now } from './signer.js'

function references(tags, text) {
  function add(name, value, ...extra) {
    if (!tags.some(tag => tag[0] === name && tag[1] === value)) tags.push([name, value, ...extra])
  }
  for (const match of text.matchAll(/(?:^|\s)#([\p{L}\p{M}\p{N}_]+)/gu)) add('t', match[1].toLowerCase())
  for (const match of text.matchAll(/\b(?:nostr:((?:note|nevent)1[a-z0-9]{6,2048})|(?:nostr:)?((?:npub|nprofile)1[a-z0-9]{6,2048}))\b/gi)) {
    try {
      const { type, data } = decode(match[1] || match[2])
      if (type === 'npub') add('p', data)
      if (type === 'nprofile') add('p', data.pubkey)
      if (type === 'note') add('q', data)
      if (type === 'nevent') {
        const hint = data.relays?.find(raw => {
          const url = URL.parse(raw)
          return url?.protocol === 'wss:' && url.hostname && !url.username && !url.password &&
            !url.search && !url.hash && url.pathname === '/' && !/(^|\.)damus\.io\.?$/i.test(url.hostname)
        })
        if (data.author) add('q', data.id, hint || '', data.author)
        else if (hint) add('q', data.id, hint)
        else add('q', data.id)
        if (data.author) add('p', data.author)
      }
    } catch { /* Leave unrecognized links as ordinary text. */ }
  }
}

function confirmed(file, picture) {
  if (!file || !/^https:\/\//.test(file.url) || file.url.length > 2048 || !hex.test(file.hash)) return false
  if (!URL.parse(file.url)?.pathname.split('/').pop()?.startsWith(file.hash)) return false
  return /^image\/(jpeg|png|gif|webp)$/.test(file.mime) || (!picture && /^video\/(mp4|webm)$/.test(file.mime))
}

export async function compose({ pool, account, action, row, value, outbox, attachments = [], picture = false, output, signal }) {
  const caption = value.trim()
  if (value.length > 8000) fail('Use at most 8,000 characters.')
  if (/nsec1[a-z0-9]{58}|(?:bunker|nostr\+walletconnect|nostrconnect):\/\//i.test(value))
    fail('Remove the private key or connection link before publishing.')
  if (!Array.isArray(attachments) || attachments.length > 32) fail('Attach at most 32 files.')
  if (picture && (action !== 'compose' || !attachments.length)) fail('Add at least one picture.')
  if (action === 'reply') note(action, row, '…') // Check the thread before requesting any uploads.
  const media = []
  let servers
  for (const [index, attachment] of attachments.entries()) {
    signal?.throwIfAborted()
    const progress = info => output({ progress: { index, ...info } })
    if (confirmed(attachment.upload, picture)) {
      media.push(attachment.upload)
      continue
    }
    if (!servers) {
      progress({ stage: 'Looking up servers' })
      servers = await serverList(pool, account.pubkey, outbox, signal)
    }
    media.push(await upload({ account, source: attachment.source, servers, picture, progress, signal }))
  }
  signal?.throwIfAborted()
  const urls = media.map(file => file.url).filter(url => !caption.includes(url))
  const content = [caption, urls.join('\n')].filter(Boolean).join('\n\n')
  const template = picture ? { kind: 20, created_at: now(), content: caption, tags: [['title', '']] }
    : note(action, row, content)
  const { tags } = template
  for (const file of media) {
    const tag = ['imeta', 'url ' + file.url, 'm ' + file.mime]
    if ([file.width, file.height].every(n => Number.isSafeInteger(n) && n > 0)) {
      tag.push('dim ' + file.width + 'x' + file.height)
    }
    tags.push([...tag, 'x ' + file.hash])
  }
  if (picture) {
    for (const mime of new Set(media.map(file => file.mime))) tags.push(['m', mime])
    for (const hash of new Set(media.map(file => file.hash))) tags.push(['x', hash])
  }
  tags.push(['client', 'Feather'])
  references(tags, caption)
  output({ progress: { stage: 'signing' } })
  return template
}
