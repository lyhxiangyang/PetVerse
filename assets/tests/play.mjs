import assert from 'node:assert/strict'

// The built-ins ship distinct, direct clips in this order. Compare the entire
// original block, including its exact endpoints and all clip options.
export function checkPlay(m, start, expected) {
  assert.deepEqual(m.actions.slice(start, start + expected.length).map(a => ({ loop: false, ...a })),
    expected.map(([id, frames, ms, reduced, pose]) => {
      assert.equal(m.events[id], id, id)
      assert(!Object.hasOwn(m.defaults, id), id)
      const clip = { id, frames, ms, loop: false, reduced }
      if (pose) clip.pose = pose
      return clip
    }))
}
