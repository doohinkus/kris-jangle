// SPDX-License-Identifier: MPL-2.0
// Copyright (C) 2026 Charles Vestal
// Kris Jangle's emulator part: load an edited song text into a carol slot.
let status;
export function attach(ctx) {
  status = ctx.status;
  const bar = document.querySelector(".bar");
  if (!bar) return;
  const pick = document.createElement("input");
  pick.type = "file";
  pick.accept = ".txt";
  pick.hidden = true;
  const slot = document.createElement("select");
  for (const [i, name] of ["JINGLE BELLS", "DECK THE HALLS", "MERRILY ON HIGH", "O CHRISTMAS TREE"].entries()) {
    const o = document.createElement("option");
    o.value = String(i);
    o.textContent = name;
    slot.appendChild(o);
  }
  slot.title = "The carol slot to replace (until reboot)";
  const btn = document.createElement("button");
  btn.type = "button";
  btn.textContent = "Load song…";
  btn.title = "Load a songs/*.txt file into this emulator, then press PLAY in Santa Clause";
  btn.addEventListener("click", () => pick.click());
  pick.addEventListener("change", async () => {
    const f = pick.files[0];
    if (!f) return;
    // Generated files carry an "arr" line with every MIDI event: send that as
    // a full arrangement. Plain song files still send just notes and bass.
    const lines = (await f.text()).split(/\r?\n/).map(l => l.split("#")[0].trim());
    const arr = lines.find(l => /^arr\b/.test(l));
    const kind = arr ? "arr" : "song";
    const text = arr ? arr.replace(/^arr\s+/, "") : lines.filter(l => /^(notes|bass)\b/.test(l)).join(" ");
    const clean = text.replace(/\s+/g, " ").trim();
    if (!clean) {
      if (status) status(`${f.name} has no song or arrangement data`);
      return;
    }
    ctx.node.port.postMessage({ type: "app", text: clean, slot: Number(slot.value), kind });
    if (status) status(`Sent ${f.name} (${kind}) to slot ${Number(slot.value) + 1} — press SEQ, then PLAY`);
    pick.value = "";
  });
  bar.insertBefore(btn, bar.querySelector("#reset"));
  bar.insertBefore(slot, btn);
  document.body.appendChild(pick);
}
export function message(m) {
  if (m && m.songDone && status) status(`Song loaded into slot ${m.slot + 1}`);
}
