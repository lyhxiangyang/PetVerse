import assert from 'node:assert/strict'

// The built-ins ship distinct, direct clips in this order. Compare the entire
// suffix so that an extra clip, hidden default or stray option cannot slip in.
export function checkPlay(m, start, expected) {
  assert.deepEqual(m.actions.slice(start).map(a => ({ loop: false, ...a })),
    expected.map(([id, frames, ms, reduced, pose]) => {
      assert.equal(m.events[id], id, id)
      assert(!Object.hasOwn(m.defaults, id), id)
      const clip = { id, frames, ms, loop: false, reduced }
      if (pose) clip.pose = pose
      return clip
    }))
}
