// Adapted from Feather's ActionLanes (MIT, Gigi). Unsigned requests live
// only in this session. The desktop journal takes over after signing.
const limits = new Map([['reaction', 64], ['repost', 32], ['vote', 8], ['zap', 32]])
const lanes = new Map([
  ['react', 'reaction'], ['undoReaction', 'reaction'],
  ['repost', 'repost'], ['undoRepost', 'repost'], ['vote', 'vote'], ['zap', 'zap']
])

class Group {
  constructor(slots) {
    this.slots = slots
    this.waiting = []
    this.running = new Map()
  }

  drain() {
    while (this.running.size < this.slots) {
      // A second operation on the same target waits without taking a slot.
      const next = this.waiting.findIndex(job => !this.running.has(job.id))
      if (next < 0) return
      const [job] = this.waiting.splice(next, 1)
      this.running.set(job.id, job)
      job.run().finally(() => {
        this.running.delete(job.id)
        this.drain()
      })
    }
  }
}

export class Actions {
  social = new Group(4)
  payments = new Group(2)
  controller = new AbortController()

  get paying() { return this.payments.running.size > 0 || this.payments.waiting.length > 0 }
  hasZap(id) {
    return this.payments.running.has(id) || this.payments.waiting.some(job => job.id === id)
  }

  submit(action, id, operation) {
    const lane = lanes.get(action)
    const group = lane === 'zap' ? this.payments : this.social
    const { signal } = this.controller
    if (!lane || signal.aborted) return false
    const jobs = [...group.waiting, ...group.running.values()]
    if (jobs.filter(job => job.lane === lane).length >= limits.get(lane)) return false
    group.waiting.push({ id, lane, run: () => operation(signal) })
    group.drain()
    return true
  }

  close() {
    this.social.waiting.length = 0
    this.payments.waiting.length = 0
    this.controller.abort()
  }
}
