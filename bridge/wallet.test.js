import { test } from 'node:test'
import assert from 'node:assert/strict'
import { createHash, randomBytes } from 'node:crypto'
import { generateSecretKey, getPublicKey, finalizeEvent, verifyEvent } from 'nostr-tools/pure'
import * as nip44 from 'nostr-tools/nip44'
import * as nip04 from 'nostr-tools/nip04'
import { bech32 } from '@scure/base'
import { checkInvoice, parseWallet, pay } from './wallet.js'

const hash = data => createHash('sha256').update(data).digest()
const service = generateSecretKey()
const pubkey = getPublicKey(service)
const secret = Buffer.from(generateSecretKey()).toString('hex')
const wallet = parseWallet('nostr+walletconnect://' + pubkey + '?relay=wss://example.org&relay=wss://second.example.org&secret=' + secret)
const proof = randomBytes(32)
const paymentHash = hash(proof).toString('hex')

test('reject insecure connections and identity keys', () => {
  assert.throws(() => parseWallet('nsec1abc'))
  assert.throws(() => parseWallet('nostr+walletconnect://' + pubkey + '?relay=ws://example.org&secret=' + secret))
})

test('bind 21 sats to the exact zap request', () => {
  // Synthetic BOLT11 fields. The wallet verifies the invoice signature before paying.
  const words = [...Array(7).fill(0), 1, 1, 20, ...bech32.toWords(hash(proof)),
    23, 1, 20, ...bech32.toWords(hash('request')), ...Array(104).fill(0)]
  const invoice = bech32.encode('lnbc210n', words, 1000)
  assert.equal(checkInvoice(invoice, 'request'), paymentHash)
  assert.throws(() => checkInvoice(invoice, 'edited'))
  assert.throws(() => checkInvoice(bech32.encode('lnbc211n', words, 1000), 'request'))
})

for (const modern of [true, false]) {
  test('send a single encrypted payment request using ' + (modern ? 'NIP-44' : 'NIP-04'), async () => {
    let reply, count = 0
    const signed = (kind, tags, content) => finalizeEvent({ kind, tags, content, created_at: 123 }, service)
    const pool = {
      get: () => signed(13194, modern ? [['encryption', 'nip44_v2 nip04']] : [], 'pay_invoice'),
      subscribe(_, filter, handlers) {
        reply = handlers.onevent
        return { close() {} }
      },
      publish(route, event) {
        assert.equal(route.length, 1)
        count++
        assert.ok(verifyEvent(event))
        const shared = nip44.getConversationKey(service, event.pubkey)
        const data = modern ? nip44.decrypt(event.content, shared) : nip04.decrypt(service, event.pubkey, event.content)
        assert.deepEqual(JSON.parse(data), { method: 'pay_invoice', params: { invoice: 'test' } })
        const result = JSON.stringify({ result_type: 'pay_invoice', result: { preimage: proof.toString('hex') } })
        const answer = modern ? nip44.encrypt(result, shared) : nip04.encrypt(service, event.pubkey, result)
        reply(signed(23195, [['p', event.pubkey], ['e', event.id]], answer))
        return [Promise.resolve()]
      }
    }
    await pay(pool, wallet, { pr: 'test', paymentHash })
    assert.equal(count, 1)
    await assert.rejects(pay(pool, wallet, { pr: 'test', paymentHash: '0'.repeat(64) }))
    assert.equal(count, 2)
  })
}
