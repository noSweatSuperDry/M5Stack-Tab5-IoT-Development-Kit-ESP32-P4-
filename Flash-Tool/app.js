// Tab5 firmware flasher: Web Serial + esptool-js. No build step; served as static files.
import { ESPLoader, Transport } from "https://unpkg.com/esptool-js@0.7.1/bundle.js";

const $ = (id) => document.getElementById(id);
const FLASH_LIMIT = 16 * 1024 * 1024;
const ROLE_LABEL = {
  bootloader: "Bootloader",
  partitions: "Partition table",
  app: "Application",
  merged: "Merged image",
  other: "Image",
};

const state = {
  port: null,
  transport: null,
  loader: null,
  chip: "",
  busy: false,
  catalog: [],
  choice: null, // { build, mode }
  custom: [], // { file, data, offset, role }
  tab: "catalog",
};

// ---------------------------------------------------------------- Logging
const terminal = {
  clean() { $("log").textContent = ""; },
  writeLine(text) { log(text); },
  write(text) { $("log").textContent += text; },
};
function log(text) {
  const pre = $("log");
  pre.textContent += `${text}\n`;
  pre.scrollTop = pre.scrollHeight;
}
function banner(text, bad = false) {
  const b = $("banner");
  b.hidden = !text;
  b.textContent = text || "";
  b.classList.toggle("bad", bad);
}
function setFlashState(text, kind = "") {
  const s = $("flash-state");
  s.textContent = text;
  s.className = `state ${kind}`;
}

// ---------------------------------------------------------------- Helpers
const hex = (n) => `0x${n.toString(16).toUpperCase()}`;
function size(bytes) {
  return bytes >= 1048576 ? `${(bytes / 1048576).toFixed(2)} MB` : `${Math.max(1, Math.round(bytes / 1024))} KB`;
}
function parseOffset(text) {
  const t = String(text).trim().toLowerCase();
  if (!/^(0x[0-9a-f]+|\d+)$/.test(t)) return NaN;
  return t.startsWith("0x") ? parseInt(t, 16) : parseInt(t, 10);
}
function guessRole(name) {
  const n = name.toLowerCase();
  if (n.includes("merged") || n.includes("factory")) return "merged";
  if (n.includes("bootloader")) return "bootloader";
  if (n.includes("partition")) return "partitions";
  return "app";
}
const DEFAULT_OFFSET = { merged: 0x0, bootloader: 0x2000, partitions: 0x8000, app: 0x10000 };
async function sha256(data) {
  if (!crypto.subtle) return null;
  const digest = await crypto.subtle.digest("SHA-256", data);
  return [...new Uint8Array(digest)].map((b) => b.toString(16).padStart(2, "0")).join("");
}
function escapeHtml(s) {
  return String(s).replace(/[&<>"']/g, (c) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" })[c]);
}

// ---------------------------------------------------------------- Browser support
function checkSupport() {
  const pill = $("support");
  if (!("serial" in navigator)) {
    pill.textContent = "Web Serial not available";
    pill.className = "pill bad";
    banner(
      location.protocol === "file:"
        ? "This browser blocks USB serial for files opened from disk. Run start-flasher.cmd and use the page it opens (http://localhost:8090) in Chrome or Edge."
        : "This browser can't talk to USB serial ports. Use desktop Chrome or Edge.",
      true,
    );
    $("connect").disabled = true;
    return;
  }
  pill.textContent = "Web Serial ready";
  pill.className = "pill ok";
  navigator.serial.addEventListener("disconnect", (e) => {
    if (state.port && e.target === state.port) {
      log("USB device unplugged.");
      resetConnection("Unplugged");
    }
  });
}

// ---------------------------------------------------------------- Connection
async function connect() {
  if (state.busy) return;
  let port;
  try {
    port = await navigator.serial.requestPort();
  } catch {
    return; // User closed the port picker.
  }
  state.busy = true;
  setConnecting(true);
  try {
    state.port = port;
    state.transport = new Transport(port, false);
    state.loader = new ESPLoader({
      transport: state.transport,
      baudrate: Number($("baud").value),
      terminal,
      debugLogging: false,
    });
    log(`Connecting at ${$("baud").value} baud…`);
    state.chip = await state.loader.main();
    const info = port.getInfo();
    $("chip").textContent = state.chip;
    $("port-info").textContent = info.usbVendorId
      ? `USB ${info.usbVendorId.toString(16).padStart(4, "0")}:${(info.usbProductId || 0).toString(16).padStart(4, "0")}`
      : "Serial port";
    $("conn-state").textContent = "Connected";
    $("device").hidden = false;
    $("connect").hidden = true;
    $("disconnect").hidden = false;
    $("baud").disabled = true;
    $("step-connect").classList.add("done");
    banner("");
    log(`Connected: ${state.chip}`);
  } catch (err) {
    log(`Connect failed: ${err.message || err}`);
    banner(
      `Couldn't talk to the device: ${err.message || err}. Close other serial monitors, try a lower flash speed, or hold BOOT while plugging in the Tab5.`,
      true,
    );
    await closeTransport();
    resetConnection("Not connected");
  } finally {
    state.busy = false;
    setConnecting(false);
    refresh();
  }
}
function setConnecting(on) {
  const b = $("connect");
  b.disabled = on;
  b.textContent = on ? "Connecting…" : "Connect";
}
async function closeTransport() {
  try {
    if (state.transport) await state.transport.disconnect();
  } catch {
    /* already closed */
  }
}
function resetConnection(status) {
  state.port = state.transport = state.loader = null;
  state.chip = "";
  $("connect").hidden = false;
  $("disconnect").hidden = true;
  $("baud").disabled = false;
  $("conn-state").textContent = status;
  $("step-connect").classList.remove("done");
  if (status === "Not connected") $("device").hidden = true;
  refresh();
}
async function disconnect() {
  if (state.busy) return;
  await closeTransport();
  log("Disconnected.");
  resetConnection("Not connected");
}

// ---------------------------------------------------------------- Firmware folder catalog
async function loadCatalog() {
  const list = $("catalog-list");
  if (location.protocol === "file:") {
    list.innerHTML = `<p class="hint">The Firmware folder can't be read from a file opened on disk. Run <code>start-flasher.cmd</code>, or use <strong>My own files</strong>.</p>`;
    return;
  }
  try {
    const res = await fetch("Firmware/firmware.json", { cache: "no-store" });
    if (!res.ok) throw new Error(`HTTP ${res.status}`);
    const data = await res.json();
    state.catalog = data.builds || [];
  } catch (err) {
    list.innerHTML = `<p class="hint">No firmware list found (${escapeHtml(err.message)}). Run <code>start-flasher.cmd</code> to scan the Firmware folder, or use <strong>My own files</strong>.</p>`;
    return;
  }
  if (!state.catalog.length) {
    list.innerHTML = `<p class="hint">The Firmware folder is empty. Copy a build folder into it and restart <code>start-flasher.cmd</code>.</p>`;
    return;
  }
  list.innerHTML = "";
  state.catalog.forEach((build, b) => {
    const title = document.createElement("p");
    title.className = "build-title";
    title.textContent = build.name;
    list.append(title);
    const meta = document.createElement("p");
    meta.className = "build-meta";
    meta.textContent = [build.version && `Version ${build.version}`, build.date, build.chip, build.notes]
      .filter(Boolean)
      .join(" · ");
    list.append(meta);
    for (const mode of modesFor(build)) {
      const label = document.createElement("label");
      label.className = "choice";
      label.innerHTML = `
        <input type="radio" name="fw" value="${b}:${mode.id}">
        <div>
          <strong>${escapeHtml(mode.title)}${mode.tag ? `<span class="tag ${mode.tagClass || ""}">${escapeHtml(mode.tag)}</span>` : ""}</strong>
          <span>${escapeHtml(mode.detail)} · ${size(mode.parts.reduce((t, p) => t + p.size, 0))}</span>
        </div>`;
      label.querySelector("input").addEventListener("change", () => {
        state.choice = { build, mode };
        refresh();
      });
      list.append(label);
    }
  });
  const first = list.querySelector("input");
  if (first) {
    first.checked = true;
    first.dispatchEvent(new Event("change"));
  }
}
function modesFor(build) {
  const by = (role) => build.parts.filter((p) => p.role === role);
  const app = by("app");
  const boot = by("bootloader");
  const table = by("partitions");
  const merged = by("merged");
  const modes = [];
  if (app.length && boot.length && table.length)
    modes.push({
      id: "full",
      title: "Full install",
      tag: "Recommended",
      detail: "Bootloader, partition table and app. Keeps Wi-Fi and settings",
      parts: [...boot, ...table, ...app],
    });
  if (app.length)
    modes.push({
      id: "app",
      title: "App update only",
      detail: "Fastest. Use when the device already runs this firmware family",
      parts: app,
    });
  if (merged.length)
    modes.push({
      id: "merged",
      title: "Single merged image",
      tag: "Clears settings",
      tagClass: "warn",
      detail: "One file at 0x0; overwrites saved data areas",
      parts: merged,
    });
  return modes;
}

// ---------------------------------------------------------------- Custom files
async function addFiles(fileList) {
  for (const file of fileList) {
    if (!file.name.toLowerCase().endsWith(".bin")) {
      log(`Skipped ${file.name}: not a .bin file.`);
      continue;
    }
    if (file.size > FLASH_LIMIT) {
      log(`Skipped ${file.name}: larger than the 16 MB flash.`);
      continue;
    }
    const data = new Uint8Array(await file.arrayBuffer());
    const role = guessRole(file.name);
    state.custom.push({ file, data, role, offset: DEFAULT_OFFSET[role] });
  }
  // Keep flash order: lowest offset first.
  state.custom.sort((a, b) => a.offset - b.offset);
  renderCustom();
  refresh();
}
function renderCustom() {
  const ul = $("custom-files");
  ul.innerHTML = "";
  state.custom.forEach((item, i) => {
    const li = document.createElement("li");
    li.innerHTML = `
      <span class="name" title="${escapeHtml(item.file.name)}">${escapeHtml(item.file.name)}</span>
      <span class="size">${size(item.data.length)}</span>
      <input type="text" value="${hex(item.offset)}" aria-label="Flash offset for ${escapeHtml(item.file.name)}">
      <button class="btn small" aria-label="Remove ${escapeHtml(item.file.name)}">Remove</button>`;
    const input = li.querySelector("input");
    input.addEventListener("input", () => {
      item.offset = parseOffset(input.value);
      input.classList.toggle("invalid", !validOffset(item.offset));
      refresh();
    });
    li.querySelector("button").addEventListener("click", () => {
      state.custom.splice(i, 1);
      renderCustom();
      refresh();
    });
    ul.append(li);
  });
}
const validOffset = (n) => Number.isInteger(n) && n >= 0 && n < FLASH_LIMIT && n % 0x1000 === 0;

// ---------------------------------------------------------------- Plan and validation
// Returns { parts:[{name, offset, size, load(), sha256?}], error? }
function currentPlan() {
  if (state.tab === "catalog") {
    if (!state.choice) return { parts: [], error: "Choose a firmware option." };
    const { build, mode } = state.choice;
    return {
      title: `${build.name} — ${mode.title}`,
      parts: mode.parts.map((p) => ({
        name: ROLE_LABEL[p.role] || p.file,
        file: p.file,
        offset: p.offset,
        size: p.size,
        sha256: p.sha256,
        load: () => fetchPart(build, p),
      })),
      chip: build.chip,
    };
  }
  if (!state.custom.length) return { parts: [], error: "Add at least one .bin file." };
  const parts = state.custom.map((c) => ({
    name: c.file.name,
    file: c.file.name,
    offset: c.offset,
    size: c.data.length,
    load: async () => c.data,
  }));
  for (const p of parts) {
    if (!validOffset(p.offset)) return { parts, error: `${p.name}: offset must be a multiple of 0x1000 below 16 MB.` };
    if (p.offset + p.size > FLASH_LIMIT) return { parts, error: `${p.name} doesn't fit in 16 MB flash at ${hex(p.offset)}.` };
  }
  const sorted = [...parts].sort((a, b) => a.offset - b.offset);
  for (let i = 1; i < sorted.length; i++)
    if (sorted[i - 1].offset + sorted[i - 1].size > sorted[i].offset)
      return { parts, error: `${sorted[i - 1].name} overlaps ${sorted[i].name}. Check the offsets.` };
  return { title: `${parts.length} file${parts.length > 1 ? "s" : ""} of your own`, parts: sorted };
}
async function fetchPart(build, part) {
  // Folder names may contain spaces, e.g. "NoSweatTime-Weather-News Dashboard".
  const url = `Firmware/${encodeURIComponent(build.folder)}/${encodeURIComponent(part.file)}`;
  const res = await fetch(url, { cache: "no-store" });
  if (!res.ok) throw new Error(`Couldn't load ${part.file} (HTTP ${res.status})`);
  return new Uint8Array(await res.arrayBuffer());
}

function refresh() {
  const plan = currentPlan();
  const summary = $("summary");
  if (plan.error) summary.textContent = plan.error;
  else
    summary.innerHTML = `Ready to write <strong>${escapeHtml(plan.title)}</strong>: ${plan.parts
      .map((p) => `${escapeHtml(p.name)} at <code>${hex(p.offset)}</code>`)
      .join(", ")}.`;
  if (!state.busy) renderParts(plan.parts);
  $("flash").disabled = state.busy || !state.loader || !!plan.error || !plan.parts.length;
  $("step-firmware").classList.toggle("done", !plan.error && plan.parts.length > 0);
}
function renderParts(parts) {
  $("parts").innerHTML = parts
    .map((p) => `<li><span>${escapeHtml(p.name)} · ${hex(p.offset)}</span><span>${size(p.size)}</span></li>`)
    .join("");
}

// ---------------------------------------------------------------- Flashing
async function flash() {
  const plan = currentPlan();
  if (plan.error || !state.loader || state.busy) return;
  if (plan.chip && state.chip && !state.chip.toUpperCase().includes(plan.chip.toUpperCase().replace(/\s/g, ""))) {
    if (!confirm(`This firmware is built for ${plan.chip}, but the connected chip is ${state.chip}. Flash anyway?`)) return;
  }
  const eraseAll = $("erase-all").checked;
  if (eraseAll && !confirm("Erase the whole flash? Wi-Fi credentials, settings and cached data will be deleted.")) return;

  state.busy = true;
  refresh();
  $("disconnect").disabled = true;
  const bar = $("bar");
  bar.classList.remove("bad");
  bar.style.width = "0%";
  banner("");
  try {
    setFlashState("Loading firmware…");
    const files = [];
    for (const p of plan.parts) {
      const data = await p.load();
      if (p.sha256) {
        const digest = await sha256(data);
        if (digest && digest !== p.sha256) throw new Error(`${p.file} is corrupt (SHA-256 mismatch). Re-copy the Firmware folder.`);
      }
      files.push({ data, address: p.offset });
      log(`Loaded ${p.file} (${size(data.length)}) for ${hex(p.offset)}`);
    }
    const total = files.reduce((t, f) => t + f.data.length, 0);
    const done = new Array(files.length).fill(0);
    const items = [...$("parts").children];
    setFlashState(eraseAll ? "Erasing flash… this can take a minute" : "Writing…");
    const started = performance.now();
    await state.loader.writeFlash({
      fileArray: files,
      flashMode: "keep",
      flashFreq: "keep",
      flashSize: "keep",
      eraseAll,
      compress: true,
      reportProgress: (index, written, length) => {
        done[index] = (written / length) * files[index].data.length;
        const pct = Math.min(100, (done.reduce((a, b) => a + b, 0) / total) * 100);
        bar.style.width = `${pct.toFixed(1)}%`;
        setFlashState(`Writing ${plan.parts[index].name} · ${Math.floor(pct)}%`);
        items.forEach((li, i) => {
          li.classList.toggle("done", i < index || (i === index && written >= length));
          li.classList.toggle("active", i === index && written < length);
        });
      },
    });
    const seconds = ((performance.now() - started) / 1000).toFixed(1);
    bar.style.width = "100%";
    items.forEach((li) => li.classList.add("done"));
    log(`Flashed ${size(total)} in ${seconds} s. Restarting device…`);
    await state.loader.after("hard_reset");
    setFlashState(`Done in ${seconds} s. The Tab5 is restarting.`, "ok");
    $("step-flash").classList.add("done");
  } catch (err) {
    bar.classList.add("bad");
    setFlashState("Flashing failed", "bad");
    banner(`Flashing failed: ${err.message || err}. Reconnect and try again; the device stays in download mode until it flashes.`, true);
    log(`Error: ${err.message || err}`);
  } finally {
    state.busy = false;
    $("disconnect").disabled = false;
    // The port is released after a reset so other tools (or a new flash) can use it.
    await closeTransport();
    resetConnection("Finished — reconnect to flash again");
  }
}

// ---------------------------------------------------------------- Wiring
function switchTab(tab) {
  state.tab = tab;
  document.querySelectorAll(".tab").forEach((t) => {
    const on = t.dataset.tab === tab;
    t.classList.toggle("active", on);
    t.setAttribute("aria-selected", on);
  });
  $("panel-catalog").hidden = tab !== "catalog";
  $("panel-custom").hidden = tab !== "custom";
  refresh();
}

document.querySelectorAll(".tab").forEach((t) => t.addEventListener("click", () => switchTab(t.dataset.tab)));
$("connect").addEventListener("click", connect);
$("disconnect").addEventListener("click", disconnect);
$("flash").addEventListener("click", flash);
$("file-input").addEventListener("change", (e) => {
  // Copy first: clearing the input empties its live FileList while files are still being read.
  addFiles([...e.target.files]);
  e.target.value = "";
});
const drop = $("drop");
["dragenter", "dragover"].forEach((ev) =>
  drop.addEventListener(ev, (e) => {
    e.preventDefault();
    drop.classList.add("over");
  }),
);
["dragleave", "drop"].forEach((ev) => drop.addEventListener(ev, () => drop.classList.remove("over")));
drop.addEventListener("drop", (e) => {
  e.preventDefault();
  addFiles([...e.dataTransfer.files]);
});
window.addEventListener("beforeunload", (e) => {
  if (state.busy) e.preventDefault();
});

checkSupport();
loadCatalog();
refresh();
