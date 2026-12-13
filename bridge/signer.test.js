import { test } from 'node:test'
import assert from 'node:assert/strict'
import { generateSecretKey, finalizeEvent, getPublicKey } from 'nostr-tools/pure'
import { approve, connect, invite, note } from './signer.js'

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
