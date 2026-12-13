import { spawn } from 'node:child_process'

// secret-tool reads the value on stdin. The command line never contains a credential.
export function keyring(action, session, run = spawn) {
  return new Promise((resolve, reject) => {
    const args = action === 'store' ? ['store', '--label=Feather Desktop'] : [action]
    const child = run('secret-tool', [...args, 'application', 'org.dergigi.feather.desktop'],
      { stdio: ['pipe', 'pipe', 'ignore'], timeout: 8000 })
    let output = ''
    child.stdout.setEncoding('utf8')
    child.stdout.on('data', part => { output += part })
    child.stdin.on('error', reject)
    child.on('error', reject)
    child.on('close', code => {
      if (code !== 0) return reject(Error('Keyring unavailable'))
      try { resolve(action === 'lookup' ? JSON.parse(output) : true) }
      catch { reject(Error('Invalid session')) }
    })
    child.stdin.end(action === 'store' ? JSON.stringify(session) : '')
  })
}
