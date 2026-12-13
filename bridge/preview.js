// Adapted from Feather's LinkPreview and YouTubePreview (MIT, Gigi).
import { lookup } from 'node:dns/promises'
import { request } from 'node:https'
import { BlockList, isIP } from 'node:net'
import { Parser } from 'htmlparser2'

const fountainLookup = 'https://api.fountain.fm/v1/search/lookup'
const maxBytes = 1024 * 1024
const media = /^(?:(?:image|audio|video)\/[a-z0-9.+_-]{1,100}|application\/(?:x-mpegurl|vnd\.apple\.mpegurl))$/
const html = type => !type || type === 'text/html' || type === 'application/xhtml+xml'
const invalid = () => Error('Preview unavailable')

const blocked = new BlockList()
for (const [prefix, bits] of [
  ['0.0.0.0', 8], ['10.0.0.0', 8], ['100.64.0.0', 10], ['127.0.0.0', 8], ['169.254.0.0', 16],
  ['172.16.0.0', 12], ['192.0.0.0', 24], ['192.0.2.0', 24], ['192.88.99.0', 24], ['192.168.0.0', 16],
  ['198.18.0.0', 15], ['198.51.100.0', 24], ['203.0.113.0', 24], ['224.0.0.0', 3]
]) blocked.addSubnet(prefix, bits)
const globalV6 = new BlockList()
globalV6.addSubnet('2000::', 3, 'ipv6')
blocked.addSubnet('2001::', 23, 'ipv6')
blocked.addSubnet('2001:db8::', 32, 'ipv6')
blocked.addSubnet('2002::', 16, 'ipv6')
blocked.addSubnet('3fff::', 20, 'ipv6')

function parse(raw, base, upgrade = false) {
  if (typeof raw !== 'string' || !raw || raw.length > 4096 || /[\x00-\x20\\\x7f]/.test(raw)) throw invalid()
  const url = new URL(raw, base)
  if (upgrade && url.protocol === 'http:' && !url.port) url.protocol = 'https:'
  if (url.protocol !== 'https:' || url.username || url.password || url.port || url.href.length > 4096 ||
      // Redirects and podcast hints bypass the reader's inline URL filter.
      url.hostname === 'attestr.xyz' || isIP(url.hostname) || url.hostname.length > 253 ||
      !/^(?:[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?\.)+[a-z]{2,63}$/.test(url.hostname) ||
      /\.(localhost|local|localdomain|internal|lan|home|arpa|onion|invalid|test)$/.test(url.hostname)) throw invalid()
  url.hash = ''
  return url
}

async function addresses(hostname) {
  const records = await lookup(hostname, { all: true })
  if (!records.length || records.some(({ address, family }) => family === 4 ? blocked.check(address)
    : !globalV6.check(address, 'ipv6') || blocked.check(address, 'ipv6'))) throw invalid()
  return records
}

// Resolve inside the TLS dial. A preflight lookup alone would allow the
// connection to resolve the same host a second time to a private address.
export function publicLookup(hostname, options, done) {
  addresses(hostname).then(records => {
    const choices = records.filter(record => !options.family || record.family === options.family)
    if (!choices.length) return done(invalid())
    if (options.all) done(null, choices)
    else done(null, choices[0].address, choices[0].family)
  }, done)
}

function deadline(signal, ms) {
  const timeout = AbortSignal.timeout(ms)
  return signal ? AbortSignal.any([signal, timeout]) : timeout
}

export async function publicUrl(raw, base, signal) {
  signal?.throwIfAborted()
  if (!raw) return ''
  const abort = deadline(signal, 5000)
  let cancel
  try {
    const url = parse(raw, base)
    await Promise.race([addresses(url.hostname), new Promise((_, reject) => {
      cancel = () => reject(invalid())
      abort.addEventListener('abort', cancel, { once: true })
    })])
    return url.href
  } catch {
    signal?.throwIfAborted()
    return ''
  } finally {
    if (cancel) abort.removeEventListener('abort', cancel)
  }
}

function youtube(url) {
  const [, path, segment] = url.pathname.split('/')
  let id
  if (url.hostname === 'youtu.be') id = path
  else if (['youtube.com', 'www.youtube.com', 'm.youtube.com', 'music.youtube.com',
    'www.youtube-nocookie.com'].includes(url.hostname)) {
    if (path === 'watch') id = url.searchParams.get('v')
    if (['shorts', 'live', 'embed'].includes(path)) id = segment
  }
  return id && /^[A-Za-z0-9_-]{11}$/.test(id) ? id : ''
}

function fountainBody(body) {
  if (typeof body === 'string' && body.length > 16384) throw invalid()
  const value = typeof body === 'string' ? JSON.parse(body) : body
  const allowed = id => typeof id === 'string' && /^podcast:(?:item:)?guid:.+$/u.test(id) && id.length <= 4096
  if (!allowed(value?.id) || (value.parent != null && !allowed(value.parent))) throw invalid()
  return JSON.stringify({ id: value.id, parent: value.parent ?? undefined })
}

function open(url, signal, data) {
  const headers = {
    Accept: 'text/html, application/xhtml+xml, application/json, application/rss+xml, */*;q=0.8',
    'Accept-Encoding': 'identity',
    'User-Agent': data ? 'Feather Desktop (podcast lookup)' : 'Feather Desktop (link preview)'
  }
  if (data) {
    headers['Content-Type'] = 'application/json'
    headers['Content-Length'] = Buffer.byteLength(data)
  }
  return new Promise((resolve, reject) => {
    const req = request(url, {
      method: data ? 'POST' : 'GET', headers, agent: false, lookup: publicLookup,
      maxHeaderSize: 16384, signal
    }, resolve)
    req.setTimeout(5000, () => req.destroy(invalid()))
    req.on('error', reject)
    req.end(data)
  })
}

async function read(response, url, limit, signal) {
  const header = response.headers['content-type'] || ''
  const type = header.split(';', 1)[0].trim().toLowerCase()
  if (media.test(type)) return { url: url.href, type, text: '' }
  if (response.headers['content-encoding'] && response.headers['content-encoding'] !== 'identity') throw invalid()
  const headOnly = html(type) && !['fountain.fm', 'www.fountain.fm', 'play.fountain.fm'].includes(url.hostname)
  const budget = limit ?? (headOnly ? 262144 : maxBytes)
  const parts = []
  let length = 0, tail = ''
  for await (const chunk of response) {
    signal.throwIfAborted()
    if (!headOnly && chunk.length > budget - length) throw invalid()
    const bytes = chunk.subarray(0, budget - length)
    parts.push(bytes)
    length += bytes.length
    if (headOnly) {
      const current = tail + bytes.toString('latin1')
      if (length >= budget || /<\/head\s*>/i.test(current)) break
      tail = current.slice(-16)
    }
  }
  const charset = /charset\s*=\s*["']?([a-z0-9._-]+)/i.exec(header)?.[1] || 'utf-8'
  const text = new TextDecoder(charset).decode(Buffer.concat(parts, length))
  return { url: url.href, type, text }
}

export async function fetchPage(raw, { signal, body, limit } = {}) {
  const abort = deadline(signal, 8000)
  abort.throwIfAborted()
  if (limit !== undefined && (!Number.isInteger(limit) || limit < 1 || limit > maxBytes)) throw invalid()
  if (body !== undefined && raw !== fountainLookup) throw invalid()
  const data = body === undefined ? undefined : fountainBody(body)
  let url = parse(raw, undefined, true)
  const seen = new Set()
  for (let hop = 0; hop < 4; hop++) {
    abort.throwIfAborted()
    if (seen.has(url.href)) throw invalid()
    seen.add(url.href)
    // Only the canonical oEmbed endpoint needs a request for video pages.
    if (youtube(url)) return { url: url.href, type: 'video/youtube', text: '' }
    const response = await open(url, abort, data)
    try {
      if (!data && [301, 302, 303, 307, 308].includes(response.statusCode)) {
        url = parse(response.headers.location, url)
        continue
      }
      if (response.statusCode < 200 || response.statusCode >= 300) throw invalid()
      return await read(response, url, limit, abort)
    } finally { response.destroy() }
  }
  throw invalid()
}

function clean(value, max) {
  if (typeof value !== 'string') return ''
  return value.replace(/[\s\p{Cc}]+/gu, ' ').trim().slice(0, max)
}

function metadata(text) {
  const fields = new Map()
  let inTitle = false, title = '', count = 0
  // Use only text and named metadata from the head. No DOM, script execution,
  // cookies, author-controlled base URL, embedded frames or external resources.
  const parser = new Parser({
    onopentag(name, attrs) {
      if (++count > 2048 || name === 'body') return parser.pause()
      if (name === 'title') inTitle = true
      if (name !== 'meta' || !attrs.content?.trim()) return
      for (const attr of [attrs.property, attrs.name]) {
        const key = attr?.toLowerCase()
        if (key && !fields.has(key)) fields.set(key, attrs.content.trim())
      }
    },
    onclosetag(name) {
      if (name === 'head') parser.pause()
      if (name === 'title') inTitle = false
    },
    ontext(value) {
      if (inTitle && title.length < 1024) title += value.slice(0, 1024 - title.length)
    }
  })
  parser.end(text)
  const meta = (...names) => names.map(name => fields.get(name)).find(Boolean)
  return {
    title: clean(meta('og:title', 'twitter:title') || title, 300),
    description: clean(meta('og:description', 'twitter:description', 'description'), 600),
    site: clean(meta('og:site_name'), 100),
    image: meta('og:image:secure_url', 'og:image', 'og:image:url', 'twitter:image', 'twitter:image:src'),
    audio: meta('og:audio:secure_url', 'og:audio', 'og:audio:url')
  }
}

async function videoMetadata(id, signal) {
  const endpoint = new URL('https://www.youtube.com/oembed')
  endpoint.searchParams.set('url', 'https://www.youtube.com/watch?v=' + id)
  endpoint.searchParams.set('format', 'json')
  const thumbnail = publicUrl('https://i.ytimg.com/vi/' + id + '/hqdefault.jpg', undefined, signal)
  const details = fetchPage(endpoint.href, { signal, limit: 32768 }).then(page => JSON.parse(page.text))
    .catch(() => { signal?.throwIfAborted(); return {} })
  const [image, info] = await Promise.all([thumbnail, details])
  return { title: clean(info?.title, 300) || 'YouTube', description: clean(info?.author_name, 300), site: 'YouTube', image }
}

export async function webMetadata(page, podcast, signal) {
  signal?.throwIfAborted()
  const url = parse(page.url)
  const base = { title: '', description: '', image: '', site: '', audio: '', duration: 0, source: url.href, mediaType: '' }
  const id = youtube(url)
  if (id) return { ...base, ...await videoMetadata(id, signal) }
  const type = page.type || ''
  if (media.test(type)) {
    if (type.startsWith('audio/') && podcast?.episode)
      return { ...base, title: 'Podcast episode', site: url.hostname, audio: url.href }
    return { ...base, mediaType: type }
  }
  if (!html(type) || typeof page.text !== 'string' || page.text.length > maxBytes) return null
  const meta = metadata(page.text)
  const [image, audio] = await Promise.all([
    publicUrl(meta.image, url, signal),
    podcast?.episode ? publicUrl(meta.audio, url, signal) : ''
  ])
  if (!meta.title && !meta.description && !image && !audio) return null
  return { ...base, ...meta, image, audio }
}
