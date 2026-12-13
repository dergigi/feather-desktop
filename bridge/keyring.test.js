import { test } from 'node:test'
import assert from 'node:assert/strict'
import { EventEmitter } from 'node:events'
import { PassThrough } from 'node:stream'
import { keyring } from './keyring.js'

test('pass credentials only on stdin and clear them on logout', async () => {
  const state = { wallet: 'dummy-private-link', client: 'dummy-client-secret' }
  let saved
  function run(binary, args) {
    assert.equal(binary, 'secret-tool')
    assert.ok(!args.join(' ').includes('dummy'))
    const child = new EventEmitter()
    child.stdin = new PassThrough()
    child.stdout = new PassThrough()
    child.stdin.on('data', data => { saved = data.toString() })
    child.stdin.on('end', () => {
      if (args[0] === 'lookup') child.stdout.write(saved)
      if (args[0] === 'clear') saved = null
      child.emit('close', 0)
    })
    return child
  }
  await keyring('store', state, run)
  assert.deepEqual(await keyring('lookup', null, run), state)
  await keyring('clear', null, run)
  assert.equal(saved, null)
})
