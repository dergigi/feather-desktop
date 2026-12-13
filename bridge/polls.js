import { hex, now } from './signer.js'
import { signerRoutes } from './relays.js'

export function verifyOpen(row, timestamp = now()) {
  const poll = row?.poll
  if (row?.kind !== 1068 || !hex.test(row.id) || !hex.test(row.author) || poll?.id !== row.id ||
      !Number.isSafeInteger(poll.created) || timestamp < poll.created ||
      (poll.endsAt != null && (!Number.isSafeInteger(poll.endsAt) || timestamp >= poll.endsAt))) {
    throw Error('This poll is closed or unavailable.')
  }
}

export function vote(row, choices) {
  verifyOpen(row)
  const { options, multiple, previousTime, selected } = row.poll
  if (!Array.isArray(options) || options.length < 2 || options.length > 64 ||
      !Array.isArray(choices) || !choices.length || choices.length > options.length ||
      (!multiple && choices.length !== 1) || !Number.isSafeInteger(previousTime)) {
    throw Error('Invalid vote')
  }
  const ids = new Set(options.map(option => option.token))
  const answers = [...new Set(choices)].sort()
  if (answers.length !== choices.length || answers.some(id => !ids.has(id) ||
      typeof id !== 'string' || !id.trim() || id.length > 256 || /[\x00-\x1f\x7f-\x9f]/.test(id))) {
    throw Error('Invalid poll option')
  }
  if (selected.length === answers.length && answers.every(id => selected.includes(id)))
    throw Error('Already voted')
  const created_at = Math.max(now(), previousTime + 1)
  if (created_at > now() + 600) throw Error('Previous vote is in the future')
  verifyOpen(row, created_at)
  return { kind: 1018, created_at, content: '', tags: [['e', row.id], ...answers.map(id => ['response', id])] }
}

export function voteRelays(row, outbox) {
  const routes = new Set()
  for (const value of [...row.poll.relays.slice(0, 8), ...outbox]) {
    const url = URL.parse(value)
    if (!url || url.protocol !== 'wss:' || url.username || url.password || url.hash ||
        url.hostname === 'purplepag.es' || !signerRoutes([url.href]).length) continue
    routes.add(url.href)
    if (routes.size === 12) break
  }
  return [...routes]
}
