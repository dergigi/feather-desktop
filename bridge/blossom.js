// Adapted from Feather's BlossomUpload, ImagePrivacy and VideoPrivacy (MIT, Gigi).
import { execFile } from 'node:child_process'
import { createHash } from 'node:crypto'
import { constants, createReadStream, createWriteStream, rmSync } from 'node:fs'
import { mkdtemp, open, readFile, rm, stat, writeFile } from 'node:fs/promises'
import { tmpdir } from 'node:os'
import { join } from 'node:path'
import { pipeline } from 'node:stream/promises'
import { fileURLToPath } from 'node:url'
import { promisify } from 'node:util'
import { verifyEvent } from 'nostr-tools/pure'
import { approve, now } from './signer.js'
import { defaults, signerRoutes } from './relays.js'

const magick = process.env.FEATHER_MAGICK || 'magick'
const execute = promisify(execFile)
const run = (program, args, options) => execute(program, args, { ...options, windowsHide: true })
// The bridge exits immediately when its parent closes stdin. Its async cleanup
// would otherwise be skipped, leaving a staged copy of the selected original.
const pending = new Set()
process.on('exit', () => {
  for (const dir of pending) {
    try { rmSync(dir, { recursive: true, force: true }) } catch { /* best effort on shutdown */ }
  }
})

async function cancellable(request, signal) {
  if (!signal) return request
  let cancel
  const stopped = new Promise((_, reject) => {
    cancel = () => reject(signal.reason)
    if (signal.aborted) cancel()
    else signal.addEventListener('abort', cancel, { once: true })
  })
  try { return await Promise.race([request, stopped]) }
  finally { signal.removeEventListener('abort', cancel) }
}

const mb = 1024 * 1024
const stagingLimit = 250 * mb
const imageLimit = 20 * mb
const requireMedia = condition => {
  if (!condition) throw Error('Unsupported or damaged media')
}
function attachmentFailure(publicMessage) {
  throw Object.assign(Error(publicMessage), { publicMessage, attachmentFailed: true })
}

export function fail(publicMessage) {
  throw Object.assign(Error(publicMessage), { publicMessage })
}

function secure(raw) {
  if (!raw || typeof raw !== 'string' || raw.length > 2048) return
  const url = URL.parse(raw)
  if (url?.protocol === 'https:' && url.hostname && !url.username && !url.password) return url
}

export async function serverList(pool, pubkey, outbox, signal) {
  const routes = [...new Set([...signerRoutes(outbox || []), ...defaults])].slice(0, 8)
  const events = await cancellable(pool.querySync(routes, { kinds: [10063], authors: [pubkey], limit: 1 },
    { maxWait: 6000, abort: signal }), signal)
  signal?.throwIfAborted()
  const latest = events.filter(e => e.kind === 10063 && e.pubkey === pubkey && e.created_at <= now() + 600 &&
    e.tags.length <= 5000 && verifyEvent(e)).sort((a, b) => b.created_at - a.created_at || a.id.localeCompare(b.id))[0]
  const servers = new Set()
  for (const [type, value] of latest?.tags || []) {
    if (type !== 'server') continue
    const url = secure(value)
    if (url && !url.search && !url.hash) servers.add(url.href.replace(/\/+$/, ''))
  }
  if (!servers.size) fail('No HTTPS Blossom servers found on your profile. Add a server in your Nostr client first.')
  if (servers.size > 16) fail('Your Blossom list has more than 16 servers.')
  return [...servers]
}

// Preserve animation and compressed pixels. Copy only rendering chunks and stop at
// the image end marker, even if the source contains an appended thumbnail or video.
function cleanPng(data) {
  const keep = new Set(['IHDR', 'PLTE', 'IDAT', 'IEND', 'tRNS', 'gAMA', 'cHRM', 'sRGB', 'sBIT', 'acTL', 'fcTL', 'fdAT'])
  const chunks = [data.subarray(0, 8)]
  let animated = false, offset = 8
  for (let i = 0; i < 16384 && offset + 12 <= data.length; i++) {
    const length = data.readUInt32BE(offset)
    const type = data.toString('latin1', offset + 4, offset + 8)
    const end = offset + length + 12
    requireMedia(end <= data.length && (i || type === 'IHDR'))
    if (type === 'acTL') animated = true
    if (keep.has(type)) chunks.push(data.subarray(offset, end))
    if (type === 'IEND') {
      requireMedia(length === 0)
      return { bytes: Buffer.concat(chunks), animated }
    }
    offset = end
  }
  throw Error('Missing PNG end marker')
}

function cleanWebp(data) {
  const chunks = [Buffer.from(data.subarray(0, 12))]
  const end = data.readUInt32LE(4) + 8
  requireMedia(end <= data.length)
  let animated = false
  function visit(from, to, frame) {
    let count = 0
    while (from < to) {
      requireMedia(++count <= 16384 && from + 8 <= to)
      const type = data.toString('latin1', from, from + 4)
      const size = data.readUInt32LE(from + 4)
      const next = from + 8 + size + (size & 1)
      requireMedia(next <= to)
      if (frame) requireMedia(['ALPH', 'VP8 ', 'VP8L'].includes(type))
      if (type === 'ANMF') {
        animated = true
        requireMedia(size > 16)
        visit(from + 24, from + 8 + size, true)
      }
      if (!frame && ['VP8X', 'VP8 ', 'VP8L', 'ALPH', 'ANIM', 'ANMF'].includes(type)) {
        const chunk = Buffer.from(data.subarray(from, next))
        if (type === 'VP8X') {
          requireMedia(size === 10)
          chunk[8] &= 0xd3
        }
        chunks.push(chunk)
      }
      from = next
    }
  }
  visit(12, end, false)
  const bytes = Buffer.concat(chunks)
  bytes.writeUInt32LE(bytes.length - 8, 4)
  return { bytes, animated }
}

function cleanGif(data) {
  const palette = flags => flags & 128 ? 3 * (2 << (flags & 7)) : 0
  let offset = 13 + palette(data[10])
  const chunks = [data.subarray(0, offset)]
  let frames = 0
  while (offset < data.length) {
    const start = offset
    const marker = data[offset++]
    if (marker === 59) {
      requireMedia(frames > 0)
      chunks.push(data.subarray(start, offset))
      return { bytes: Buffer.concat(chunks), animated: true }
    }
    let extension
    if (marker === 44) {
      requireMedia(++frames <= 10000)
      offset += 10 + palette(data[offset + 8])
    } else {
      requireMedia(marker === 33)
      extension = data[offset++]
    }
    while (true) {
      requireMedia(offset < data.length)
      const length = data[offset++]
      if (!length) break
      offset += length
    }
    const block = data.subarray(start, offset)
    const loop = extension === 255 && block.length === 19 && block[2] === 11 && block[14] === 3 && block[15] === 1 &&
      ['NETSCAPE2.0', 'ANIMEXTS1.0'].includes(block.toString('latin1', 3, 14))
    if (marker === 44 || loop || (extension === 249 && block.length === 8 && block[2] === 4)) chunks.push(block)
  }
  throw Error('Missing GIF trailer')
}

function cleanJpeg(data) {
  const chunks = [data.subarray(0, 2)]
  let offset = 2
  while (offset < data.length && chunks.length < 16384) {
    requireMedia(data[offset] === 0xff)
    while (data[offset] === 0xff) offset++
    const marker = data[offset++]
    if (marker === 0xd9) {
      chunks.push(data.subarray(offset - 2, offset))
      return { bytes: Buffer.concat(chunks), animated: false }
    }
    requireMedia(marker > 1 && (marker < 0xd0 || marker > 0xd8))
    const length = data.readUInt16BE(offset)
    requireMedia(length >= 2 && offset + length <= data.length)
    const adobe = marker === 0xee && length === 14 && data.toString('latin1', offset + 2, offset + 7) === 'Adobe'
    if (adobe || ((marker < 0xe0 || marker > 0xef) && marker !== 0xfe))
      chunks.push(data.subarray(offset - 2, offset + length))
    offset += length
    if (marker === 0xda) {
      const first = offset
      while (offset < data.length) {
        if (data[offset] !== 0xff) offset++
        else if (data[offset + 1] === 0 || (data[offset + 1] >= 0xd0 && data[offset + 1] <= 0xd7)) offset += 2
        else break
      }
      chunks.push(data.subarray(first, offset))
    }
  }
  throw Error('Missing JPEG end marker')
}

// A WebP can have a lossy VP8 photo, lossless VP8L pixels, or a separate
// alpha plane. Read chunk headers only, including for files over 20 MiB.
async function inspectWebp(input, size) {
  const file = await open(input, 'r')
  try {
    const header = Buffer.alloc(12)
    requireMedia((await file.read(header, 0, 12, 0)).bytesRead === 12)
    const end = header.readUInt32LE(4) + 8
    requireMedia(end <= size)
    let offset = 12, animated = false, lossless = false, photo = false
    for (let count = 0; offset < end; count++) {
      requireMedia(count < 16384 && end - offset >= 8)
      const { bytesRead } = await file.read(header, 0, 9, offset)
      requireMedia(bytesRead >= 8)
      const type = header.toString('latin1', 0, 4)
      const length = header.readUInt32LE(4)
      offset += 8 + length + (length & 1)
      requireMedia(offset <= end)
      if (type === 'VP8X') {
        requireMedia(length === 10 && bytesRead === 9)
        animated ||= !!(header[8] & 2)
        lossless ||= !!(header[8] & 16)
      }
      animated ||= type === 'ANIM' || type === 'ANMF'
      lossless ||= type === 'VP8L' || type === 'ALPH'
      photo ||= type === 'VP8 '
    }
    return { animated, lossless: lossless || !photo }
  } finally { await file.close() }
}

async function prepareImage(input, dir, format, size, screenshot, signal, report) {
  const limits = ['-limit', 'memory', '192MiB', '-limit', 'map', '256MiB', '-limit', 'disk', '256MiB',
    '-limit', 'thread', '2', '-limit', 'time', '90', '-limit', 'list-length', '10000']
  const options = { timeout: 95000, signal, maxBuffer: 65536 }
  let image = format + ':' + input + '[0]'
  if (format === 'heif') {
    // Use the reader's decoder even when ImageMagick lacks its HEIC delegate.
    // It rejects sequences and applies the same crop, rotation and reflection.
    const decoded = join(dir, 'decoded.png')
    await run(process.env.FEATHER_EXECUTABLE, ['--prepare-heif', input, decoded], options)
    image = 'png:' + decoded
  }
  const { stdout } = await run(magick, ['identify', ...limits, '-ping', '-format', '%w %h %[orientation] %z %[channels]', image], options)
  const [w, h, orientation, depth, channels] = stdout.split(' ')
  requireMedia(+w > 0 && +h > 0 && +w * +h <= 100000000)
  if (size > imageLimit && format === 'png') {
    // ImageMagick may report only the first frame of an APNG. Inspect the
    // chunk leading up to IDAT ourselves before allowing conversion.
    const handle = await open(input, 'r')
    try {
      const header = Buffer.alloc(8)
      let offset = 8, pixels = false
      for (let i = 0; i < 16384 && offset + 12 <= size; i++) {
        const { bytesRead } = await handle.read(header, 0, 8, offset)
        requireMedia(bytesRead === 8)
        const type = header.toString('latin1', 4)
        if (type === 'acTL') fail('Animated pictures must be at most 20 MB.')
        if (type === 'IDAT') { pixels = true; break }
        offset += header.readUInt32BE(0) + 12
      }
      requireMedia(pixels)
    } finally { await handle.close() }
  }
  const webp = format === 'webp' ? await inspectWebp(input, size) : null
  if (webp?.animated && size > imageLimit) fail('Animated pictures must be at most 20 MB.')
  const rotated = !['Undefined', 'TopLeft'].includes(orientation)
  const clean = { jpeg: cleanJpeg, png: cleanPng, webp: cleanWebp, gif: cleanGif }[format]
  let stripped
  if (clean && size <= imageLimit) {
    const { bytes, animated } = clean(await readFile(input))
    if ((animated || webp?.animated) && rotated) fail('Cannot safely rotate an animated picture.')
    if (!rotated) {
      const path = join(dir, 'clean.' + format)
      await writeFile(path, bytes)
      stripped = { path, mime: 'image/' + format, width: +w, height: +h }
      if (animated || webp?.animated || bytes.length <= 2 * mb) return stripped
    }
  }
  // Larger animation containers must not silently collapse to one frame.
  if (!stripped && format !== 'jpeg' && format !== 'heif') {
    if (format === 'gif') fail('Animated pictures must be at most 20 MB.')
    const { stdout: frames } = await run(magick, ['identify', ...limits, '-ping', '-format', '%n ', format + ':' + input], options)
    requireMedia(frames.trim() === '1')
  }
  const optimize = size > 2 * mb
  const lossless = screenshot || format === 'png' || webp?.lossless || channels?.endsWith('a')
  // WebP stores 8-bit channels. Keep higher precision and very wide
  // screenshots in PNG, and never shrink transparent or lossless artwork.
  const useWebp = lossless && optimize && +depth <= 8 && Math.max(+w, +h) <= 16383
  const resize = optimize && !lossless ? ['-resize', '2560x2560>'] : []
  report({ stage: 'Compressing image', size })
  for (const target of useWebp ? ['webp', 'png'] : [lossless ? 'png' : 'jpeg']) {
    const path = join(dir, 'optimized.' + target)
    const encoding = target === 'webp' ? ['-define', 'webp:lossless=true', '-define', 'webp:exact=true']
      : target === 'png' ? ['-define', 'png:exclude-chunk=all'] : ['-quality', optimize ? '85' : '95']
    try {
      const { stdout: dimensions } = await run(magick, [...limits, image, '-auto-orient', ...resize,
        '-strip', ...encoding, '-write', path, '-format', '%w %h', 'info:'], options)
      const [width, height] = dimensions.trim().split(' ').map(Number)
      requireMedia(width > 0 && height > 0)
      const output = (await stat(path)).size
      requireMedia(output > 0)
      if (stripped && (await stat(stripped.path)).size <= output) return stripped
      if (target === 'webp' && output > imageLimit) continue
      return { path, mime: 'image/' + target, width, height, compressed: optimize && output < size }
    } catch (error) {
      if (signal?.aborted) throw error
      if (stripped) return stripped
      if (target !== 'webp') throw error
    }
  }
}

async function prepareVideo(input, dir, demux, signal) {
  const args = ['-v', 'error', '-protocol_whitelist', 'file', '-f', demux, '-i', input]
  const { stdout } = await run(process.env.FEATHER_FFPROBE || 'ffprobe', [...args, '-select_streams', 'V:0', '-show_entries',
    'stream=codec_name,width,height', '-of', 'json'], { timeout: 30000, signal })
  const stream = JSON.parse(stdout).streams[0]
  requireMedia(stream && stream.width > 0 && stream.height > 0)
  const webm = ['vp8', 'vp9'].includes(stream.codec_name)
  const path = join(dir, webm ? 'clean.webm' : 'clean.mp4')
  // Keep every camera and audio track. Uppercase V excludes attached cover art.
  await run(process.env.FEATHER_FFMPEG || 'ffmpeg', ['-nostdin', ...args, '-map', '0:V', '-map', '0:a?', '-map_chapters', '-1',
    '-map_metadata', '-1', '-map_metadata:s', '-1', '-c', 'copy', path], { timeout: 180000, signal })
  return { path, mime: webm ? 'video/webm' : 'video/mp4' }
}

async function prepare(source, dir, picture, signal, report) {
  const path = fileURLToPath(source)
  const handle = await open(path, constants.O_RDONLY | constants.O_NONBLOCK | constants.O_NOFOLLOW)
  const input = join(dir, 'input')
  const head = Buffer.alloc(32)
  let originalSize
  try {
    const info = await handle.stat()
    if (!info.isFile() || !info.size || info.size > stagingLimit) fail('Choose a non-empty local file up to 250 MB.')
    originalSize = info.size
    // Inspect exactly the bytes staged for upload. A recording may still
    // be growing, or a file manager may be replacing a copy in place.
    let copied = 0, lastUpdate = Date.now()
    const stream = handle.createReadStream({ start: 0, end: info.size - 1, autoClose: false })
    await pipeline(stream, async function* (chunks) {
      for await (const chunk of chunks) {
        if (copied < head.length) chunk.copy(head, copied)
        copied += chunk.length
        if (Date.now() - lastUpdate >= 150) {
          report({ stage: 'Reading attachment', size: copied })
          lastUpdate = Date.now()
        }
        yield chunk
      }
    }, createWriteStream(input, { flags: 'wx' }), { signal })
    const after = await handle.stat()
    if (copied !== originalSize || after.size !== originalSize || after.mtimeMs !== info.mtimeMs)
      fail('The attachment changed while Feather was reading it. Choose it again.')
    report({ stage: 'Checking media format', size: copied })
  } finally { await handle.close() }
  const type = head.toString('latin1', 4, 8)
  const brand = head.toString('latin1', 8, 12)
  const magic = head.readUInt32BE(0)
  let format
  if ((magic >>> 8) === 0xffd8ff) format = 'jpeg'
  else if (head.toString('hex', 0, 8) === '89504e470d0a1a0a') format = 'png'
  else if (head.toString('latin1', 0, 4) === 'RIFF' && brand === 'WEBP') format = 'webp'
  else if (/^GIF8[79]a$/.test(head.toString('latin1', 0, 6))) format = 'gif'
  else if (type === 'ftyp' && ['avif', 'heic', 'heix', 'mif1'].includes(brand)) format = 'heif'
  const screenshot = /screen[ _-]?(?:shot|capture)/i.test(path)
  if (!format && picture) fail('Photo posts require pictures.')
  if (!format && type !== 'ftyp' && magic !== 0x1a45dfa3) fail('Choose JPEG, PNG, GIF, WebP, HEIC, AVIF, MP4, MOV or WebM.')
  report({ stage: 'Removing metadata', size: originalSize })
  const result = format ? await prepareImage(input, dir, format, originalSize, screenshot, signal, report)
    : await prepareVideo(input, dir, type === 'ftyp' ? 'mov' : 'matroska', signal)
  const { size } = await stat(result.path)
  if (!size || size > (format ? imageLimit : stagingLimit))
    fail(format ? 'The cleaned picture exceeds 20 MB.' : 'The cleaned video exceeds 250 MB.')
  const hash = createHash('sha256')
  for await (const chunk of createReadStream(result.path, { signal })) hash.update(chunk)
  return { ...result, size, originalSize: result.compressed ? originalSize : undefined, hash: hash.digest('hex') }
}

// A server can echo an authorization token or a private URL in its error
// text. Keep only the status and a local description in notices and drafts.
const refusals = new Map([
  [400, 'Invalid upload request'], [401, 'Authorization rejected'], [402, 'Payment required'],
  [403, 'Upload forbidden'], [404, 'Upload endpoint missing'], [405, 'Uploads unsupported'],
  [408, 'Request timed out'], [413, 'File too large'], [415, 'Unsupported file type'],
  [429, 'Too many requests'], [503, 'Server unavailable'], [507, 'Server storage full']
])

function failureReason(error) {
  if (error?.publicMessage) return error.publicMessage
  if (error?.name === 'TimeoutError') return 'Timed out'
  if (error?.cause?.code === 'ENOTFOUND') return 'Server not found'
  return 'Connection failed'
}

async function put(server, file, authorization, mirror, progress, signal) {
  const timeout = AbortSignal.timeout(mirror ? 15000 : 300000)
  const abort = signal ? AbortSignal.any([signal, timeout]) : timeout
  let sent = 0, percent = -1
  async function* bytes() {
    for await (const chunk of createReadStream(file.path, { signal: abort })) {
      sent += chunk.length
      const next = Math.min(98, Math.floor(100 * sent / file.size))
      if (percent !== next) progress('Uploading', percent = next)
      yield chunk
      if (sent === file.size) progress('Waiting for server', 99)
    }
  }
  const body = mirror ? JSON.stringify({ url: mirror }) : bytes()
  const response = await fetch(server + (mirror ? '/mirror' : '/upload'), {
    method: 'PUT', redirect: 'error', signal: abort, body, duplex: 'half',
    headers: { Authorization: authorization, 'X-SHA-256': file.hash,
      'Content-Type': mirror ? 'application/json' : file.mime,
      'Content-Length': String(mirror ? Buffer.byteLength(body) : file.size) }
  })
  if (!response.ok) {
    await response.body?.cancel()
    if (mirror && [404, 405, 501].includes(response.status)) return put(server, file, authorization, null, progress, signal)
    const reason = refusals.get(response.status) || 'Upload rejected'
    fail(reason + ' (HTTP ' + response.status + ')')
  }
  if (!response.body) fail('Missing upload receipt')
  let length = 0
  const chunks = []
  for await (const chunk of response.body) {
    length += chunk.length
    if (length > 32768) fail('Oversized upload receipt')
    chunks.push(chunk)
  }
  let descriptor
  try { descriptor = JSON.parse(Buffer.concat(chunks).toString()) }
  catch { fail('Invalid upload receipt') }
  if (descriptor?.sha256 !== file.hash || descriptor.size !== file.size)
    fail('Upload receipt does not match the file')
  const url = secure(descriptor.url)
  if (!url?.pathname.split('/').pop()?.startsWith(file.hash)) fail('Invalid media URL')
  return url.href
}

export async function upload({ account, source, servers, picture, progress: report, signal }) {
  const dir = await mkdtemp(join(tmpdir(), 'feather-blossom-'))
  pending.add(dir)
  try {
    report({ stage: 'Reading attachment' })
    const file = await prepare(source, dir, picture, signal, report).catch(error => {
      if (signal?.aborted) throw error
      if (error.publicMessage) attachmentFailure(error.publicMessage)
      if (error.code === 'ENOENT' && error.syscall?.startsWith('spawn'))
        fail('Install ImageMagick and FFmpeg to prepare attachments.')
      attachmentFailure('Cannot prepare this attachment safely. Choose another file.')
    })
    signal?.throwIfAborted()
    const { path, ...media } = file
    const progress = (stage, percent, confirmed, failedServers) => report({
      stage, percent, size: media.size, originalSize: media.originalSize,
      media: confirmed, failedServers
    })
    const created_at = now() - 1
    const tags = [['t', 'upload'], ['x', file.hash], ['expiration', String(created_at + 1800)],
      ...[...new Set(servers.map(s => new URL(s).hostname))].map(host => ['server', host])]
    progress('Waiting for signer')
    const label = file.mime.startsWith('image/') ? 'image' : 'video'
    const template = { kind: 24242, created_at, tags, content: 'Upload ' + label + ' to your Blossom servers' }
    const auth = await cancellable(approve(account, template, signal), signal)
      .catch(() => fail('The signer did not approve this upload.'))
    const token = 'Nostr ' + Buffer.from(JSON.stringify(auth)).toString('base64')
    let url
    // Keep an accurate list even if the user cancels during mirroring.
    const failures = new Map()
    const pendingCopies = new Set(servers)
    const outstanding = () => [...new Set([...pendingCopies].map(address => {
      const host = new URL(address).host
      return failures.has(address) ? host + ' · ' + failures.get(address) : host
    }))]
    for (const server of servers) {
      signal?.throwIfAborted()
      progress(url ? 'Mirroring' : 'Connecting')
      try {
        const result = await put(server, file, token, url, progress, signal)
        pendingCopies.delete(server)
        const first = !url
        url ||= result
        progress('Uploaded', 100, first ? { ...media, url } : undefined, outstanding())
      } catch (error) {
        signal?.throwIfAborted()
        failures.set(server, failureReason(error))
        if (url) progress('Uploaded', 100, undefined, outstanding())
      }
    }
    if (!url) {
      const details = outstanding()
      const extra = details.length > 2 ? ' (+' + (details.length - 2) + ')' : ''
      attachmentFailure('Upload failed. ' + details.slice(0, 2).join(' · ') + extra)
    }
    return { ...media, url }
  } finally {
    await rm(dir, { recursive: true, force: true })
    pending.delete(dir)
  }
}
