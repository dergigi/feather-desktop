import { decode } from 'nostr-tools/nip19'
import { fail, serverList, upload } from './blossom.js'
import { hex, note, now } from './signer.js'

function references(tags, text) {
  function add(name, value, ...extra) {
    if (!tags.some(tag => tag[0] === name && tag[1] === value)) tags.push([name, value, ...extra])
  }
  // Consume links first so a URL fragment never becomes a public hashtag.
  // Match the reader's Unicode boundaries, including joined emoji and flag tags.
  const tokens = /(?:https?:\/\/|blossom:)[^\s<>"']+|(?<![\p{L}\p{N}\p{M}\p{So}\p{Sk}_\/])#[\p{L}\p{N}\p{So}_][\p{L}\p{N}\p{M}\p{So}\p{Sk}_\u{200D}\u{E0020}-\u{E007F}]*/giu
  for (const [token] of text.matchAll(tokens)) {
    if (token.startsWith('#')) add('t', token.slice(1).toLowerCase())
  }
  // Use Android's separate windows for mentions and quotes. As in the
  // editor, a pointer inside a web URL is part of the link.
  let mentions = 0, quotes = 0
  const pointers = /(?:https?:\/\/|blossom:)[^\s<>"']+|\b(?:nostr:((?:note|nevent)1[a-z0-9]{6,2048})|(?:nostr:)?((?:npub|nprofile)1[a-z0-9]{6,2048}))\b/gi
  for (const match of text.matchAll(pointers)) {
    if (!match[1] && !match[2]) continue
    if (match[1] ? ++quotes > 16 : ++mentions > 32) continue
    try {
      const { type, data } = decode(match[1] || match[2])
      if (type === 'npub') add('p', data)
      if (type === 'nprofile') add('p', data.pubkey)
      if (type === 'note') add('q', data, '', '')
      if (type === 'nevent') {
        if (tags.some(tag => tag[0] === 'q' && tag[1] === data.id)) continue
        const hint = data.relays?.find(raw => {
          const url = URL.parse(raw)
          return url?.protocol === 'wss:' && url.hostname && !url.username && !url.password &&
            !url.search && !url.hash && url.pathname === '/' && !/(^|\.)damus\.io\.?$/i.test(url.hostname)
        })
        add('q', data.id, hint || '', data.author || '')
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

const sensitive = /nsec1[a-z0-9]{58}|(?:bunker|nostr\+walletconnect|nostrconnect):\/\//i

// Picker results are already hosted. Only sign the selected original, never
// preview URLs, and recheck saved metadata before starting any local uploads.
function gifMedia(gifs, caption, picture) {
  const media = new Map()
  for (const gif of gifs) {
    const { url, width, height, format, bytes, title = '' } = gif || {}
    if (typeof url !== 'string' || url.length > 2048 || !url.startsWith('https://gifs.nostr.build/') ||
        /[\s\\\p{Cc}]/u.test(url) || !URL.canParse(url))
      fail('Remove the invalid GIF and choose it again.')
    if ((!picture && !caption.includes(url)) || media.has(url)) continue
    if (!['gif', 'webp'].includes(format) ||
        ![width, height].every(n => Number.isSafeInteger(n) && n > 0 && n <= 32768) ||
        (bytes != null && (!Number.isSafeInteger(bytes) || bytes < 0)) ||
        typeof title !== 'string' || [...title].length > 300 || /\p{Cc}/u.test(title) ||
        sensitive.test(url) || sensitive.test(title))
      fail('Remove the invalid GIF and choose it again.')
    media.set(url, { url, width, height, mime: 'image/' + format, bytes, title })
  }
  return media
}

// Shared notes can queue more files than will fit in a single post.
// A Blossom link needs at least https://, a host, a slash and the SHA-256.
const minimumLink = 10 + 64
const fullDraft = 'Shorten the draft or remove attachments to make room for the uploaded links.'

export async function uploadAttachments({ pool, account, outbox, preferredServer, attachments, picture, output, signal,
  caption, remaining = 8000 - (caption?.length || 0) }) {
  if (!Array.isArray(attachments) || attachments.length > 256) fail('Queue at most 256 files.')
  if (picture && attachments.length > 32) fail('Attach at most 32 files.')
  if (!Number.isInteger(remaining) || remaining < 0 || remaining > 8000) fail(fullDraft)
  // Draft uploads append a newline per link. Send puts a blank line after the caption.
  let separator = caption === undefined ? 1 : caption ? 2 : 0
  const reserved = new Set()
  function reserve(url) {
    if (picture || reserved.has(url) || caption?.includes(url)) return
    remaining -= separator + url.length
    separator = 1
    reserved.add(url)
    if (remaining < 0) fail(fullDraft)
  }
  let pending = 0
  for (const attachment of attachments) {
    if (attachment.upload == null) ++pending
    else {
      // Never replace a saved upload with whatever now occupies its local path.
      if (!confirmed(attachment.upload, picture)) fail('Remove the invalid upload and attach the file again.')
      reserve(attachment.upload.url)
    }
  }
  if (!picture && caption !== undefined && pending &&
      pending * minimumLink + separator + pending - 1 > remaining) fail(fullDraft)
  const uploads = new Map()
  function remember(file) {
    // Match the photo strip when multiple paths resolve to one Blossom URL.
    if (picture) uploads.delete(file.url)
    uploads.set(file.url, file)
  }
  let servers
  for (const [index, attachment] of attachments.entries()) {
    signal?.throwIfAborted()
    const progress = info => output({ progress: { index, source: attachment.source, ...info } })
    if (attachment.upload != null) {
      remember(attachment.upload)
      continue
    }
    if (!picture && remaining < minimumLink + separator) fail(fullDraft)
    if (!servers) {
      progress({ stage: 'Looking up servers' })
      servers = await serverList(pool, account.pubkey, outbox, signal)
      // A local preference may reorder the current signed list, never add to it.
      const index = servers.indexOf(preferredServer)
      if (index > 0) servers.unshift(...servers.splice(index, 1))
    }
    const file = await upload({ account, source: attachment.source, servers, picture, progress, signal })
    // The editor already has the receipt if the returned URL is too long.
    reserve(file.url)
    remember(file)
  }
  signal?.throwIfAborted()
  return uploads
}

export async function compose({ pool, account, action, row, value, outbox, preferredServer, attachments = [], gifs = [], picture = false, output, signal }) {
  const caption = value.trim()
  if (value.length > 8000) fail('Use at most 8,000 characters.')
  if (sensitive.test(value))
    fail('Remove the private key or connection link before publishing.')
  if (!Array.isArray(attachments) || !Array.isArray(gifs) || gifs.length > 32) fail('Attach at most 32 files.')
  const selected = gifMedia(gifs, caption, picture)
  const count = attachments.length + selected.size
  if (picture && count > 32) fail('Attach at most 32 files.')
  if (picture && (action !== 'compose' || !count)) fail('Add at least one picture.')
  if (action === 'reply') note(action, row, '…') // Check the thread before requesting any uploads.
  const uploads = await uploadAttachments({ pool, account, outbox, preferredServer, attachments, picture, output, signal, caption })
  const urls = [...uploads.keys()].filter(url => !caption.includes(url))
  const content = [caption, urls.join('\n')].filter(Boolean).join('\n\n')
  if (!picture && content.length > 8000) fail('Shorten the draft to make room for the uploaded links.')
  const template = picture ? { kind: 20, created_at: now(), content: caption, tags: [['title', '']] }
    : note(action, row, content)
  const { tags } = template
  const media = [...new Map([...uploads, ...selected]).values()]
  for (const file of media) {
    const tag = ['imeta', 'url ' + file.url, 'm ' + file.mime]
    if ([file.width, file.height].every(n => Number.isSafeInteger(n) && n > 0)) {
      tag.push('dim ' + file.width + 'x' + file.height)
    }
    if (file.hash) tag.push('x ' + file.hash)
    else {
      if (file.bytes != null) tag.push('size ' + file.bytes)
      if (file.title.trim()) tag.push('alt ' + file.title)
    }
    tags.push(tag)
  }
  if (picture) {
    for (const mime of new Set(media.map(file => file.mime))) tags.push(['m', mime])
    for (const hash of new Set(media.map(file => file.hash).filter(Boolean))) tags.push(['x', hash])
  }
  tags.push(['client', 'Feather Desktop'])
  references(tags, caption)
  output({ progress: { stage: 'signing' } })
  return template
}
