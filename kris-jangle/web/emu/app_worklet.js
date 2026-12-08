// SPDX-License-Identifier: MPL-2.0
// Copyright (C) 2026 Charles Vestal
// The worklet side: a song text becomes SysEx frames the app takes as RAM-only
// overrides (APP_SYSEX, app_sysex in app.c). The app's own part uses fm1App
// message; fm1Part belongs to the emulator parts loaded after us.
globalThis.fm1App = {
  message(fm1, m) {
    if (!m.text || !fm1.ex || !fm1.ex.web_sx_in || !fm1.ex.web_sx_in_buf) return;
    const op = m.kind === "arr" ? 0x02 : 0x01;
    const slot = m.slot | 0;
    const send = (frame) => {
      if (frame.length > fm1.ex.web_sx_in_max()) return;
      new Uint8Array(fm1.ex.memory.buffer, fm1.ex.web_sx_in_buf(), frame.length).set(frame);
      fm1.ex.web_sx_in(frame.length);
    };
    if (op === 0x01) {
      const frame = [0xF0, 0x7D, 0x53, 0x01, slot];
      for (const ch of m.text) frame.push(ch.charCodeAt(0) & 0x7F);
      frame.push(0xF7);
      send(frame);
    } else {
      // A full arrangement exceeds one 640-byte USB frame: 55 events a part.
      const events = m.text.split(" ").filter(t => t);
      const count = Math.ceil(events.length / 55) || 1;
      for (let part = 0; part < count; part++) {
        const frame = [0xF0, 0x7D, 0x53, 0x02, slot, part, count];
        for (const ch of events.slice(part * 55, part * 55 + 55).join(" ")) frame.push(ch.charCodeAt(0) & 0x7F);
        frame.push(0xF7);
        send(frame);
      }
    }
    fm1.port.postMessage({ type: "app", songDone: true, slot });
  }
};
