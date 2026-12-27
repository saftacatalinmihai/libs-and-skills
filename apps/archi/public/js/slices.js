// Long work in short slices, so the page keeps drawing at full speed.

const channel = new MessageChannel(), waiting = [];
channel.port1.onmessage = () => { waiting.shift()?.(); if (waiting.length === 0) channel.port1.unref?.(); };
channel.port1.unref?.();

// Lets the browser handle input and draw, then carries on. setTimeout would add 4 ms each time.
export const nextTurn = () => new Promise((resolve) => { channel.port1.ref?.(); waiting.push(resolve); channel.port2.postMessage(0); });

// Runs a generator to its end, `slice` milliseconds at a time. The generator yields where it
// may pause. stop() abandons it.
export function runSliced(steps, done, slice = 5) {
  let stopped = false;
  (async () => {
    for (;;) {
      await nextTurn(); // also before the first slice, so the caller has the handle first
      if (stopped) return;
      const end = performance.now() + slice;
      while (performance.now() < end) {
        const step = steps.next();
        if (step.done) { if (!stopped) done(step.value); return; }
      }
    }
  })();
  return { stop() { stopped = true; } };
}
