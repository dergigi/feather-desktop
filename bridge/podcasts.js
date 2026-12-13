// Adapted from Feather's LinkPreview.kt and FountainLinks.kt (MIT, Gigi).
import { Parser } from 'htmlparser2'
import { fetchPage, publicUrl, webMetadata } from './preview.js'

const episodePrefix = 'podcast:item:guid:'
const showPrefix = 'podcast:guid:'
const fountainId = /^[a-zA-Z0-9_-]{1,128}$/
const empty = { title: '', description: '', image: '', site: '', audio: '', duration: 0, source: '', mediaType: '' }

function clean(value) {
  return typeof value === 'string' && value.trim() !== 'null' ? value.trim().slice(0, 300) : ''
}

function duration(value) {
  if (typeof value !== 'string' && typeof value !== 'number') return 0
  const parts = String(value).trim().split(':')
  if (parts.length > 3 || parts.some(p => !/^\d+(?:\.\d+)?$/.test(p))) return 0
  const seconds = parts.reduce((sum, part) => sum * 60 + Number(part), 0)
  return seconds <= 604800 ? Math.trunc(seconds * 1000) : 0
}

async function media(raw, signal) {
  if (typeof raw !== 'string' || raw.length > 4096 || !/^https:\/\//i.test(raw)) return ''
  return publicUrl(raw, undefined, signal)
}

function fountain(raw) {
  const url = URL.parse(raw)
  if (url?.protocol !== 'https:' || url.username || url.password || url.port ||
      !['fountain.fm', 'www.fountain.fm', 'play.fountain.fm'].includes(url.hostname)) return ''
  const [, type, id] = /^\/(episode|show)\/([a-zA-Z0-9_-]{1,128})\/?$/.exec(url.pathname) || []
  return id ? 'https://fountain.fm/' + type + '/' + id : ''
}

async function fountainInfo(info, source, episode, signal) {
  if (!info || typeof info !== 'object') return null
  const audio = episode ? await media(info.audio, signal) : ''
  if (episode && !audio) return null
  const title = clean(info.title)
  const image = await media(info.image, signal)
  const site = clean(info.subtitle) || clean(info.publisher) || 'Fountain'
  if (!title && !image && !audio) return null
  return { ...empty, source, title, site, audio, image, duration: duration(info.duration) }
}

async function directory(ref, guid, signal) {
  const body = { id: ref.id }
  if (ref.episode) body.parent = ref.parentId
  const page = await fetchPage('https://api.fountain.fm/v1/search/lookup', { signal, body, limit: 1048576 })
  const { hits } = JSON.parse(page.text)
  if (!Array.isArray(hits) || hits.length > 32) return null
  const type = ref.episode ? 'episode' : 'show'
  const matches = hits.filter(hit => hit?._guid === guid && hit._type === type.toUpperCase() &&
    (!ref.episode || (Array.isArray(hit.links) && hit.links.includes(ref.parentId.replace(/^podcast:/, 'show:')))))
  if (matches.length !== 1 || typeof matches[0]._id !== 'string') return null
  const hit = matches[0]
  const prefix = type + ':id:'
  const id = hit._id.startsWith(prefix) ? hit._id.slice(prefix.length) : hit._id
  if (!fountainId.test(id)) return null
  return fountainInfo(hit.info, 'https://fountain.fm/' + type + '/' + id, ref.episode, signal)
}

// Next streams JSON fragments mixed with opaque records. Read just the
// balanced episode object, respecting escaped quotes and braces in strings.
function objectEnd(text, start) {
  let quoted = false, depth = 0
  for (let i = start; i < text.length; i++) {
    const c = text[i]
    if (quoted && c === '\\') i++
    else if (c === '"') quoted = !quoted
    else if (!quoted && c === '{') depth++
    else if (!quoted && c === '}' && --depth === 0) return i + 1
  }
  return -1
}

function streamedEpisode(html, id, guid) {
  const chunks = []
  let script
  const parser = new Parser({
    onopentag(name) { if (name === 'script') script = '' },
    ontext(text) { if (script !== undefined) script += text },
    onclosetag(name) {
      if (name !== 'script' || script === undefined) return
      const match = /^self\.__next_f\.push\((.*)\);?$/s.exec(script.trim())
      script = undefined
      if (!match) return
      try {
        const args = JSON.parse(match[1])
        if (Array.isArray(args) && args[0] === 1 && typeof args[1] === 'string') chunks.push(args[1])
      } catch { /* Ignore non-JSON script data. */ }
    }
  })
  parser.end(html)
  const text = chunks.join('')
  const pattern = /"episode"\s*:\s*(?=\{)/g
  let info
  while (pattern.exec(text)) {
    const start = pattern.lastIndex
    const end = objectEnd(text, start)
    if (end < 0) break
    pattern.lastIndex = end
    let episode
    try { episode = JSON.parse(text.slice(start, end)) } catch { continue }
    // Never descend into products, purchase options or subscriber enclosures.
    if (episode._type !== 'EPISODE' || episode._id !== id || !episode.info?.audio) continue
    if (guid && episode._guid && episode._guid !== guid) throw Error('Mismatched episode GUID')
    if (info && info.audio !== episode.info.audio) throw Error('Ambiguous Fountain episode')
    info = episode.info
  }
  return info
}

async function feed(page, ref, guid, signal) {
  // Retain channel metadata and at most one matching item. A second hit
  // with the same GUID is ambiguous, regardless of its position in the feed.
  const stack = []
  const show = {}
  let channel = 0, item, match
  const parser = new Parser({
    onopentag(name, attrs) {
      if (stack.length >= 128) throw Error('Feed nesting limit')
      stack.push({ name, attrs, text: '' })
      if (name === 'channel') {
        if (show.found) throw Error('Multiple podcast channels')
        show.found = true
        channel = stack.length
      } else if (channel && stack.length === channel + 1 && name === 'item') item = {}
    },
    ontext(text) {
      const field = stack.at(-1)
      if (field && field.text.length <= 4096) field.text += text
    },
    onclosetag() {
      const depth = stack.length - channel
      const { name, attrs, text } = stack.pop()
      if (!channel) return
      if (depth === 0) { channel = 0; return }
      if (depth === 1 && name === 'item') {
        if (ref.episode && item.guid === guid) {
          if (match || item.ambiguous) throw Error('Ambiguous podcast episode')
          match = item
        }
        item = undefined
        return
      }
      if (depth === 2 && stack.at(-1)?.name === 'image' && name === 'url') show.cover = text.trim()
      if (depth !== (item ? 2 : 1)) return
      const record = item || show
      if (name === 'title') record.title = clean(text)
      if (name === 'itunes:image') record.image = attrs.href
      if (name === 'podcast:guid' && !item) {
        if (show.guid && show.guid !== text.trim()) throw Error('Ambiguous podcast channel')
        show.guid = text.trim()
      }
      if (!item) return
      if (name === 'guid') {
        if (item.guid !== undefined) item.ambiguous = true
        item.guid = text.trim()
      }
      if (name === 'itunes:duration') item.duration = duration(text)
      if (name === 'enclosure' && /^audio\//i.test(attrs.type || '')) {
        if (item.audio && item.audio !== attrs.url) item.ambiguous = true
        item.audio = attrs.url
      }
    }
  }, { xmlMode: true })
  parser.end(page.text)
  const parent = ref.episode ? ref.parentId : ref.id
  if (!show.found || (show.guid && parent && parent !== showPrefix + show.guid)) return null
  const audio = ref.episode ? await media(match?.audio, signal) : ''
  if (ref.episode && !audio) return null
  const title = ref.episode ? match.title : show.title
  const image = await media(match?.image || show.image || show.cover, signal)
  if (!title && !image && !audio) return null
  return { ...empty, title: title || '', site: show.title || '', audio, image,
    duration: match?.duration || 0, source: page.url }
}

async function hinted(raw, ref, guid, signal, parentFeed = false) {
  const canonical = fountain(raw)
  const page = await fetchPage(canonical || raw, { signal })
  if (/\/(?:xml|rss\+xml|atom\+xml)$/.test(page.type)) return feed(page, ref, guid, signal)
  // A show page may advertise its newest episode. A parent feed is useful
  // only when it actually contains the requested episode GUID.
  if (ref.episode && (parentFeed || canonical.includes('/show/'))) return null
  if (canonical.includes('/episode/') && canonical === fountain(page.url)) {
    const info = streamedEpisode(page.text, canonical.split('/').pop(), guid)
    const resolved = await fountainInfo(info, canonical, true, signal)
    if (resolved) return resolved
  }
  const metadata = await webMetadata(page, ref, signal)
  return metadata ? { ...empty, ...metadata, source: canonical || page.url } : null
}

async function lookup(parent, signal) {
  if (!parent?.startsWith(showPrefix)) return ''
  const guid = parent.slice(showPrefix.length)
  if (!/^[a-f0-9-]{36}$/i.test(guid)) return ''
  const url = 'https://lookup.wherever.audio/feed-url-for-guid/' + guid.toLowerCase()
  const page = await fetchPage(url, { signal, limit: 4096 })
  return media(page.text.trim(), signal)
}

export async function podcastMetadata(reference, signal) {
  // A failed optional source must not prevent a later exact match.
  async function optional(request) {
    signal?.throwIfAborted()
    try { return await request() } catch { return null }
    finally { signal?.throwIfAborted() }
  }
  signal?.throwIfAborted()
  const ref = reference
  if (typeof ref?.id !== 'string' || ref.id.length > 4096) return null
  const prefix = ref.episode ? episodePrefix : showPrefix
  const guid = ref.id.startsWith(prefix) ? ref.id.slice(prefix.length) : ''
  const hint = ref.url ? await optional(() => hinted(ref.url, ref, guid, signal, ref.url === ref.feedUrl)) : null
  if (!guid || (hint && (!ref.episode || hint.audio))) return hint
  const parent = ref.episode ? ref.parentId : ref.id
  if (typeof parent === 'string' && parent.startsWith(showPrefix) && parent.length > showPrefix.length && parent.length <= 4096) {
    const hit = await optional(() => directory(ref, guid, signal))
    if (hit) return hit
  }
  const url = ref.feedUrl && !fountain(ref.feedUrl) ? ref.feedUrl : await optional(() => lookup(parent, signal))
  if (!url || url === ref.url) return hint
  const rss = await optional(() => hinted(url, ref, guid, signal, true))
  return rss && (!ref.episode || rss.audio) ? rss : hint
}
