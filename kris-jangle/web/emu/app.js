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
    // The text files carry SPDX comments and a name line; the app only takes
    // the notes and bass fields, so send exactly those.
    const lines = (await f.text()).split(/\r?\n/)
      .map(l => l.split("#")[0].trim())
      .filter(l => /^(notes|bass)\b/.test(l));
    const text = lines.join(" ").replace(/\s+/g, " ").trim();
    if (!text) {
      if (status) status(`${f.name} has no notes or bass lines`);
      return;
    }
    ctx.node.port.postMessage({ type: "app", text, slot: Number(slot.value) });
    if (status) status(`Sent ${f.name} to slot ${Number(slot.value) + 1} — press SEQ, then PLAY`);
    pick.value = "";
  });
  bar.insertBefore(btn, bar.querySelector("#reset"));
  bar.insertBefore(slot, btn);
  document.body.appendChild(pick);
}
export function message(m) {
  if (m && m.songDone && status) status(`Song loaded into slot ${m.slot + 1}`);
}
