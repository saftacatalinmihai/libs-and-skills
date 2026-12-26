// Browser side of presence/presence.c: my pointer goes out, everyone's comes back smoothed.
export const FLAG = { POINTER: 1, DRAG: 2, RESIZE: 4, CONNECT: 8, EDIT: 16 };

const SELECTION_MAX = 8;

// FNV-1a. Record ids are strings, the wire carries 32-bit hashes.
export function hashId(text) {
  let hash = 0x811c9dc5;
  for (let i = 0; i < text.length; i++) hash = Math.imul(hash ^ text.charCodeAt(i), 0x01000193);
  return hash >>> 0 || 1;
}

export async function createPresence(send, source) {
  const { instance } = await WebAssembly.instantiate(await source, {});
  const wasm = instance.exports, { buffer } = wasm.memory;
  const packet = new Uint8Array(buffer, wasm.packet_buffer(), wasm.packet_capacity());
  const size = wasm.shown_size(), input = new DataView(buffer, wasm.input_buffer(), size), shown = wasm.shown_buffer();
  let active = false;

  const reset = () => wasm.client_init();
  reset();

  return {
    reset,
    // Nothing is sent while I am alone. The server keeps what I said last.
    setActive(on) { active = on; },
    interval: () => wasm.client_interval(), // milliseconds between two updates
    receive(bytes) {
      if (bytes.length > packet.length) return;
      packet.set(bytes);
      wasm.client_receive(bytes.length);
    },
    // Sends what changed since the last time, if anything did.
    update(me) {
      if (!active) return;
      input.setUint32(4, me.view ? hashId(me.view) : 0, true);
      input.setUint32(8, me.flags, true);
      const count = Math.min(me.selection.length, SELECTION_MAX);
      input.setUint32(12, count, true);
      for (let i = 0; i < count; i++) input.setUint32(16 + i * 4, hashId(me.selection[i]), true);
      [me.x, me.y, me.dragX, me.dragY, me.dragW, me.dragH, me.cameraX, me.cameraY, me.cameraW]
        .forEach((value, i) => input.setFloat32(48 + i * 4, value || 0, true));
      const length = wasm.client_update(me.follow || 0);
      if (length > 0) send(packet.slice(0, length));
    },
    // Everyone in my view, after smoothing by dt seconds. moving: another frame is worth drawing.
    sample(dt) {
      const result = wasm.client_sample(dt), count = result & 0xffff, people = [];
      const u32 = new Uint32Array(buffer, shown, (count * size) / 4), f32 = new Float32Array(buffer, shown, (count * size) / 4);
      for (let at = 0; at < u32.length; at += size / 4) {
        people.push({
          peer: u32[at], view: u32[at + 1], flags: u32[at + 2], selection: Array.from(u32.subarray(at + 4, at + 4 + u32[at + 3])),
          x: f32[at + 12], y: f32[at + 13], dragX: f32[at + 14], dragY: f32[at + 15], dragW: f32[at + 16], dragH: f32[at + 17],
          cameraX: f32[at + 18], cameraY: f32[at + 19], cameraW: f32[at + 20],
        });
      }
      return { moving: result > 0xffff, people };
    },
  };
}
