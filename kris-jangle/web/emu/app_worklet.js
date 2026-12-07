// SPDX-License-Identifier: MPL-2.0
// Copyright (C) 2026 Charles Vestal
// The worklet side: a song text becomes a SysEx frame the app takes as a
// RAM-only carol override (APP_SYSEX, app_sysex in app.c). The app's own part
// uses fm1App.message; fm1Part belongs to the emulator parts loaded after us.
globalThis.fm1App = {
  message(fm1, m) {
    if (!m.text || !fm1.ex || !fm1.ex.web_sx_in || !fm1.ex.web_sx_in_buf) return;
    const frame = [0xF0, 0x7D, 0x53, 0x01, m.slot | 0];
    for (const ch of m.text) frame.push(ch.charCodeAt(0) & 0x7F);
    frame.push(0xF7);
    if (frame.length > fm1.ex.web_sx_in_max()) return;
    new Uint8Array(fm1.ex.memory.buffer, fm1.ex.web_sx_in_buf(), frame.length).set(frame);
    fm1.ex.web_sx_in(frame.length);
    fm1.port.postMessage({ type: "app", songDone: true, slot: m.slot | 0 });
  }
};
