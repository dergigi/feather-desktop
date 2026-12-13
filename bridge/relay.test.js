import { test } from 'node:test'
import assert from 'node:assert/strict'
import { once } from 'node:events'
import { WebSocket, WebSocketServer } from 'ws'
import { SimplePool, useWebSocketImplementation } from 'nostr-tools/pool'
import { generateSecretKey, getPublicKey, finalizeEvent, verifyEvent } from 'nostr-tools/pure'
import * as nip44 from 'nostr-tools/nip44'
import { connect, approve, note, now } from './signer.js'

test('exchange signed NIP-46 messages over a loopback WebSocket', { timeout: 8000 }, async t => {
  const relay = new WebSocketServer({ host: '127.0.0.1', port: 0 })
  await once(relay, 'listening')
  const local = 'ws://127.0.0.1:' + relay.address().port
  useWebSocketImplementation(class extends WebSocket {
    constructor(url) {
      assert.equal(new URL(url).hostname, 'example.org')
      super(local)
    }
  })
  const pool = new SimplePool()
  t.after(() => {
    pool.destroy()
    for (const socket of relay.clients) socket.terminate()
    relay.close()
  })

  const remote = generateSecretKey()
  const user = generateSecretKey()
  const methods = []
  relay.on('connection', socket => {
    let sub
    socket.on('message', data => {
      const [type, event] = JSON.parse(data)
      if (type === 'REQ') sub = event
      if (type !== 'EVENT') return
      assert.equal(event.kind, 24133)
      assert.ok(verifyEvent(event))
      socket.send(JSON.stringify(['OK', event.id, true, '']))
      const shared = nip44.getConversationKey(remote, event.pubkey)
      const { id, method, params } = JSON.parse(nip44.decrypt(event.content, shared))
      methods.push(method)
      const result = method === 'connect' ? 'ack' : method === 'get_public_key' ? getPublicKey(user)
        : JSON.stringify(finalizeEvent(JSON.parse(params[0]), user))
      const signed = finalizeEvent({ kind: 24133, created_at: now(), tags: [['p', event.pubkey]],
        content: nip44.encrypt(JSON.stringify({ id, result }), shared) }, remote)
      socket.send(JSON.stringify(['EVENT', sub, signed]))
    })
  })
  const account = await connect(pool, 'bunker://' + getPublicKey(remote) + '?relay=wss://example.org&secret=abc')
  assert.equal(account.pubkey, getPublicKey(user))
  const event = await approve(account, note('compose', null, 'test only'))
  assert.ok(verifyEvent(event))
  assert.deepEqual(methods, ['connect', 'get_public_key', 'sign_event'])
  await account.signer.close()
})
