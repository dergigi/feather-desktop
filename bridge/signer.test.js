import { test } from 'node:test'
import assert from 'node:assert/strict'
import { generateSecretKey, finalizeEvent, getPublicKey } from 'nostr-tools/pure'
import { approve, connect, invite, note, resume } from './signer.js'

test('QR encodes a one-time app connection, never an identity key', () => {
  const { key, uri, image } = invite()
  assert.equal(new URL(uri).hostname, getPublicKey(key))
  assert.match(image, /^data:image\/gif;base64,/)
  assert.ok(!uri.includes(Buffer.from(key).toString('hex')))
})
test('raw keys and public identities cannot log in', async () => {
  for (const input of ['a'.repeat(64), 'npub1abc', 'nsec1abc', 'name@example.com'])
    await assert.rejects(connect(null, input))
})
test('reject a valid signature over different text or by another identity', async () => {
  const key = generateSecretKey()
  const pubkey = getPublicKey(key)
  const template = note('compose', null, 'hello')
  for (const [secret, content] of [[key, 'edited'], [generateSecretKey(), 'hello']]) {
    const signer = { signEvent: t => finalizeEvent({ ...t, content }, secret) }
    await assert.rejects(approve({ signer, pubkey }, template))
  }
})
test('distinguish the thread root from the direct parent', () => {
  const row = { root: 'a'.repeat(64), id: 'b'.repeat(64), author: 'c'.repeat(64), kind: 1 }
  assert.deepEqual(note('reply', row, 'hello').tags.map(t => t[3]), ['root', 'reply', undefined])
  assert.equal(note('react', row).kind, 7)
})

import * as nip44 from 'nostr-tools/nip44'

for (const method of ['bunker', 'qr']) {
  test('complete ' + method + ' pairing and sign with a distinct remote identity', async () => {
    const remote = generateSecretKey()
    const user = generateSecretKey()
    const pair = method === 'qr' ? invite() : null
    const input = 'bunker://' + getPublicKey(remote) + '?relay=wss://example.org&secret=abc'
    const methods = []
    let respond
    const pool = {
      subscribe(_, filter, handlers) {
        const client = filter['#p'][0]
        const shared = nip44.getConversationKey(remote, client)
        respond = result => handlers.onevent(finalizeEvent({
          kind: 24133, created_at: 123, tags: [['p', client]],
          content: nip44.encrypt(JSON.stringify(result), shared)
        }, remote))
        if (!filter.authors) queueMicrotask(() => respond({ result: new URL(pair.uri).searchParams.get('secret') }))
        return { close() {} }
      },
      publish(_, event) {
        const key = nip44.getConversationKey(remote, event.pubkey)
        const { method, id, params } = JSON.parse(nip44.decrypt(event.content, key))
        methods.push(method)
        const result = method === 'connect' ? 'ack' : method === 'get_public_key' ? getPublicKey(user)
          : JSON.stringify(finalizeEvent(JSON.parse(params[0]), user))
        queueMicrotask(() => respond({ id, result }))
        return [Promise.resolve()]
      }
    }
    const session = await connect(pool, input, pair, AbortSignal.timeout(3000))
    assert.equal(session.pubkey, getPublicKey(user))
    assert.ok(!methods.includes('sign_event'))
    const event = await approve(session, note('compose', null, 'hello'))
    assert.equal(event.pubkey, session.pubkey)
    assert.equal(event.content, 'hello')
    await session.signer.close()
    const restored = await resume(pool, session.session)
    assert.equal(restored.pubkey, session.pubkey)
    await restored.signer.close()
    await assert.rejects(resume(pool, { ...session.session, pubkey: getPublicKey(remote) }))
  })
}

test('photo replies preserve the original root when replying to a comment', () => {
  const photo = { id: 'a'.repeat(64), author: 'b'.repeat(64), kind: 20 }
  const first = note('reply', photo, 'Where?')
  const reply = note('reply', { id: 'c'.repeat(64), author: 'd'.repeat(64), kind: 1111,
    root: photo.id, rootKind: '20', rootAuthor: photo.author }, 'Here.')
  assert.equal(first.kind, 1111)
  assert.deepEqual(reply.tags.slice(0, 3), first.tags.slice(0, 3))
  assert.equal(reply.tags[3][1], 'c'.repeat(64))
})
