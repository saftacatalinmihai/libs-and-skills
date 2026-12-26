// Browser side of presence/presence.c: my pointer goes out, everyone's comes back smoothed.
export const FLAG = { POINTER: 1, DRAG: 2, RESIZE: 4, CONNECT: 8, EDIT: 16 };

const SLOTS_SELECTION = 8;
const SEND_MS = 50;
const HEARTBEAT_MS = 1000;

// FNV-1a. Record ids are strings, the wire carries 32-bit hashes.
export function hashId(text) {
  let hash = 0x811c9dc5;
  for (let i = 0; i < text.length; i++) hash = Math.imul(hash ^ text.charCodeAt(i), 0x01000193);
  return hash >>> 0 || 1;
}

export async function createPresence(send, source) {
  const { instance } = await WebAssembly.instantiate(await source, {});
  const wasm = instance.exports;
  const buffer = wasm.memory.buffer;
  const packet = new Uint8Array(buffer, wasm.packet_buffer(), wasm.packet_capacity());
  const size = wasm.peer_size(), slots = wasm.slot_count();
  const input = new DataView(buffer, wasm.input_buffer(), size);
  const frame = new DataView(buffer, wasm.frame_buffer(), size * slots);
  const seconds = () => performance.now() / 1000;
  let lastSent = 0, lastBytes = "", active = false;

  const reset = () => {
    const seed = crypto.getRandomValues(new Uint32Array(2));
    wasm.client_init(seed[0], seed[1]);
    lastSent = 0; lastBytes = "";
  };
  reset();

  const drain = () => { for (let n; (n = wasm.packet_pop()) > 0;) send(packet.slice(0, n)); };

  return {
    reset,
    setActive(on) { if (on !== active) { active = on; reset(); } },
    receive(bytes) {
      if (bytes.length > packet.length) return;
      packet.set(bytes);
      wasm.client_receive(bytes.length, seconds());
      drain();
    },
    // Call often. Sends at most 20 times a second, and once a second when nothing changes.
    update(me) {
      const now = performance.now();
      if (!active || now - lastSent < SEND_MS) return;
      input.setUint32(4, me.view ? hashId(me.view) : 0, true);
      input.setUint32(8, me.flags, true);
      const selection = me.selection.slice(0, SLOTS_SELECTION);
      input.setUint32(12, selection.length, true);
      [me.x, me.y, me.dragX, me.dragY, me.dragW, me.dragH, me.cameraX, me.cameraY, me.cameraW]
        .forEach((value, i) => input.setFloat32(16 + i * 4, value || 0, true));
      for (let i = 0; i < SLOTS_SELECTION; i++) input.setUint32(56 + i * 4, i < selection.length ? hashId(selection[i]) : 0, true);
      const bytes = String.fromCharCode(...new Uint8Array(buffer, input.byteOffset, size));
      if (wasm.client_joined() && bytes === lastBytes && now - lastSent < HEARTBEAT_MS) return;
      lastBytes = wasm.client_joined() ? bytes : "";
      lastSent = now;
      wasm.client_send(seconds());
      drain();
    },
    // Everyone's state after smoothing by dt seconds. moving: another frame is worth drawing.
    sample(dt) {
      const moving = wasm.client_sample(dt) === 1;
      const people = [];
      for (let slot = 1; slot < slots; slot++) {
        const at = slot * size;
        const u32 = (offset) => frame.getUint32(at + offset, true);
        const f32 = (offset) => frame.getFloat32(at + offset, true);
        if (u32(0) === 0) continue;
        people.push({
          peer: u32(0), view: u32(4), flags: u32(8), x: f32(16), y: f32(20),
          dragX: f32(24), dragY: f32(28), dragW: f32(32), dragH: f32(36),
          cameraX: f32(40), cameraY: f32(44), cameraW: f32(48),
          selection: Array.from({ length: u32(12) }, (_, i) => u32(56 + i * 4)),
        });
      }
      return { moving, people };
    },
  };
}
