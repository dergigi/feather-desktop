// Adapted from Feather's Nip05Identity.kt (MIT, Gigi).
import { get } from 'node:https'
import { createInterface } from 'node:readline'
import { domainToASCII } from 'node:url'
import { publicLookup } from './preview.js'

const limit = 256 * 1024
const malformed = { status: 'invalid', reason: 'malformed' }
const unavailable = { status: 'unavailable', reason: 'network' }
const labels = /^(?:[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?\.)+(?:[a-z]{2,63}|xn--[a-z0-9-]{1,58}[a-z0-9])$/
const reserved = /\.(?:localhost|local|localdomain|internal|lan|home|arpa|onion|invalid|test|example)$/

function record(bytes, name, pubkey) {
  try {
    const text = new TextDecoder('utf-8', { fatal: true }).decode(bytes).trimStart()
    if (text.startsWith('<')) return { status: 'invalid', reason: 'html' }
    const data = JSON.parse(text)
    if (!data || typeof data !== 'object' || Array.isArray(data)) return malformed
    // Ignore relay recommendations and all other fields. A numeric name
    // must not match an array index in a malformed names record.
    const names = data.names
    if (names && typeof names === 'object' && !Array.isArray(names) &&
        Object.hasOwn(names, name) && names[name] === pubkey)
      return { status: 'valid', reason: 'match' }
    return { status: 'invalid', reason: 'mismatch' }
  } catch { return malformed }
}

async function verify({ name, domain, pubkey }, signal) {
  if (typeof name !== 'string' || !/^[a-z0-9._-]{1,320}$/.test(name) ||
      typeof pubkey !== 'string' || !/^[0-9a-f]{64}$/.test(pubkey) ||
      typeof domain !== 'string' || domain.length > 253 || !labels.test(domain) ||
      domainToASCII(domain) !== domain) return malformed
  if (reserved.test(domain)) return unavailable

  // Only the name reaches the domain. Resolve public addresses in the TLS
  // connection itself and never follow a redirect or reuse another socket.
  const url = new URL(`https://${domain}/.well-known/nostr.json`)
  url.searchParams.set('name', name)
  const response = await new Promise((resolve, reject) => {
    const req = get(url, {
      headers: { Accept: 'application/json', 'Accept-Encoding': 'identity' },
      lookup: publicLookup, agent: false, maxHeaderSize: 16384, signal
    }, resolve)
    req.setTimeout(5000, () => req.destroy(new Error('Timeout')))
    req.once('upgrade', (res, socket) => { socket.destroy(); resolve(res) })
    req.on('error', reject)
  })
  try {
    const code = response.statusCode
    if (code === 429 || code >= 500) return { status: 'unavailable', reason: 'server', code }
    if ([301, 302, 303, 307, 308].includes(code)) return { status: 'invalid', reason: 'redirect', code }
    if (code === 404) return { status: 'invalid', reason: 'missing', code }
    if (code < 200 || code >= 300) return { status: 'invalid', reason: 'http', code }
    const encoding = response.headers['content-encoding']
    if (encoding && encoding !== 'identity') return unavailable
    const oversized = { status: 'invalid', reason: 'oversized' }
    if (Number(response.headers['content-length']) > limit) return oversized
    let size = 0
    const chunks = []
    for await (const chunk of response) {
      size += chunk.length
      if (size > limit) return oversized
      chunks.push(chunk)
    }
    return record(Buffer.concat(chunks, size), name, pubkey)
  } finally { response.destroy() }
}

// Qt owns the two active slots and the expiring identity/key cache.
const running = new Map()
const input = createInterface({ input: process.stdin })
input.on('close', () => process.exit(0))
input.on('line', async line => {
  let request
  try { request = JSON.parse(line) } catch { return }
  const ticket = request?.ticket
  if (typeof ticket !== 'string' || !ticket) return
  running.get(ticket)?.abort()
  running.delete(ticket)
  if (Object.keys(request).length === 1) return

  const controller = new AbortController()
  running.set(ticket, controller)
  const signal = AbortSignal.any([controller.signal, AbortSignal.timeout(8000)])
  let result
  try { result = await verify(request, signal) } catch { result = unavailable }
  if (running.get(ticket) !== controller) return
  running.delete(ticket)
  process.stdout.write(JSON.stringify({ ticket, ...result }) + '\n')
})
