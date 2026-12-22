/* The Board's page script. Every page works without it; it adds: the typed
 * post kept through sign-in, similar requests while you type, votes and
 * follows without a reload, and the waiting page that notices the email
 * link was opened elsewhere. */
(() => {
  const ESC = { "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" };
  const esc = v => String(v).replace(/[&<>"']/g, c => ESC[c]);
  // The page's words in its language (src/pages/layout.js puts them in
  // #zb-t, with English's counts); a word not there stays in English
  const WORDS = (() => { try { return JSON.parse(document.getElementById("zb-t").textContent) || {}; } catch { return {}; } })();
  const LANG = (() => { try { return document.documentElement.lang || "en"; } catch { return "en"; } })();
  // English's one-forms, for the helpers run with no page (the tests)
  const ONE = { "{n} votes": "1 vote" };
  function T(key, params = {}) {
    let v = WORDS[key];
    if (v == null) v = (Number(params.n) === 1 && ONE[key]) || key;
    if (v && typeof v === "object") { try { v = v[new Intl.PluralRules(LANG === "en" ? "en-GB" : LANG).select(Number(params.n) || 0)] ?? v.other; } catch { v = v.other; } }
    return String(v).replace(/\{(\w+)\}/g, (m, k) => (k in params ? String(params[k]) : m));
  }
  const STATUS = { new: T("New"), accepted: T("Accepted"), progress: T("In progress"), ready: T("Ready to test"), released: T("Released") };
  const KEY = "zb-draft";

  const ZB = {
    saveDraft(store, kind, fields) {
      try { store.setItem(KEY, JSON.stringify({ kind, fields, at: Date.now() })); } catch {}
    },
    loadDraft(store, kind) {
      try {
        const d = JSON.parse(store.getItem(KEY) || "null");
        return d && d.kind === kind && Date.now() - d.at < 7 * 864e5 ? d.fields : null;
      } catch { return null; }
    },
    clearDraft(store) { try { store.removeItem(KEY); } catch {} },
    similarHtml(list) {
      if (!list || !list.length) return "";
      return `<p class="small">${esc(T("Is it one of these? Your vote counts more than a second post."))}</p><ul class="simlist">${list.map(s =>
        `<li><span><a href="/board/${Number(s.id)}" target="_blank" rel="noopener"><b>${esc(s.title)}</b></a><small>${esc(T("{n} votes", { n: Number(s.votes) }))} · ${esc(STATUS[s.status] || "")}</small></span></li>`).join("")}</ul>`;
    },
    // A Helpful press: the pill's next state, shown at once
    helpfulNext(pressed, count) {
      const c = Math.max(0, count + (pressed ? -1 : 1));
      return { pressed: !pressed, count: c, text: ` ${T("Helpful")} · ${c}`, label: T("Helpful, {n}", { n: c }) };
    },
    // The comment box's pictures and video: how many, and the ones kept (3 and 1)
    picCount(pics, vids = 0) {
      if (!pics && !vids) return T("Up to 3 pictures and 1 video");
      return [pics ? T("{n} of 3 pictures", { n: pics }) : "", vids ? T("1 video") : ""].filter(Boolean).join(", ");
    },
    keepPics(list, drop) {
      let p = 0, v = 0;
      return Array.from(list).filter((x, i) => i !== drop && (ZB.isVideoFile(x) ? ++v <= 1 : ++p <= 3));
    },
    // Videos: told by their type or name; sent as they are only when the
    // browser cannot make them smaller, and only an MP4 or MOV the Board takes
    isVideoFile(f) { return !!f && typeof f === "object" && (/^video\//.test(f.type || "") || /\.(mp4|m4v|mov|webm|mkv)$/i.test(f.name || "")); },
    asIs(f) { return f.size <= 25 * 1024 * 1024 && (/^video\/(mp4|quicktime)$/.test(f.type || "") || /\.(mp4|m4v|mov)$/i.test(f.name || "")); },
    videoSize(w, h) {
      const s = Math.min(1, 1280 / Math.max(w, h)), even = n => Math.max(2, Math.floor(n * s / 2) * 2);
      return [even(w), even(h)];
    },
  };
  ZB.T = T;
  globalThis.ZB = ZB;
  if (typeof document === "undefined") return;

  const store = (() => { try { return window.localStorage; } catch { return null; } })();
  const flags = (() => { try { return window.sessionStorage; } catch { return null; } })();

  // A post that reached its page: the kept text is no longer needed
  if (/^\/board\/\d+$/.test(location.pathname) && flags && flags.getItem("zb-sent")) { flags.removeItem("zb-sent"); if (store) ZB.clearDraft(store); }

  const form = document.querySelector("form[data-draft]");
  if (form && store) {
    const kind = form.elements.kind.value;
    const sel = n => form.elements[n];
    const val = n => (sel(n) ? sel(n).value : "");
    const fields = () => ({ title: val("title"), body: val("body"), handheld: val("handheld"), handheld_other: val("handheld_other"), board: val("board"), found_on: val("found_on") });
    const kept = ZB.loadDraft(store, kind);
    if (kept && !sel("title").value && !sel("body").value) {
      sel("title").value = kept.title || ""; sel("body").value = kept.body || "";
      if (sel("handheld_other")) sel("handheld_other").value = kept.handheld_other || "";
      for (const n of ["handheld", "found_on", "board"]) if (sel(n) && kept[n] && [...sel(n).options].some(o => o.value === kept[n])) sel(n).value = kept[n];
    }
    form.addEventListener("input", () => ZB.saveDraft(store, kind, fields()));
    form.addEventListener("change", () => ZB.saveDraft(store, kind, fields()));
    form.addEventListener("submit", () => { ZB.saveDraft(store, kind, fields()); if (flags) flags.setItem("zb-sent", "1"); });

    // the title's count, n/120
    const count = form.querySelector("[data-count]");
    const tally = () => { if (count) { const n = sel("title").value.length, max = sel("title").maxLength; count.textContent = `${n}/${max}`; count.classList.toggle("near", n > max - 15); } };
    sel("title").addEventListener("input", tally); tally();
    const box = form.querySelector("[data-similar]");
    let t = 0, last = "";
    const look = async () => {
      const q = form.elements.title.value.trim();
      if (q === last) return;
      last = q;
      if (q.length < 4) { box.innerHTML = ""; return; }
      try {
        const r = await fetch(`/board/api/similar?q=${encodeURIComponent(q)}&handheld=${encodeURIComponent(form.elements.handheld.value)}`);
        if (q === last) box.innerHTML = ZB.similarHtml(await r.json());
      } catch {}
    };
    form.elements.title.addEventListener("input", () => { clearTimeout(t); t = setTimeout(look, 250); });
    look();
  }

  // Votes without a reload; the form still works on its own
  document.addEventListener("submit", async e => {
    const f = e.target.closest(".voteform");
    if (!f) return;
    e.preventDefault();
    const b = f.querySelector(".vote"), n = b.querySelector("span");
    const on = !b.classList.contains("on");
    b.classList.toggle("on", on);
    b.setAttribute("aria-pressed", String(on));
    n.textContent = String(Number(n.textContent) + (on ? 1 : -1));
    b.classList.remove("bump"); void b.offsetWidth; b.classList.add("bump");
    say(on ? "voted" : "unvoted");
    try {
      const r = await fetch(f.action, { method: "POST", body: new FormData(f), redirect: "follow" });
      if (new URL(r.url).pathname === "/board/signin") location.href = r.url;
      document.cookie = "zb_ok=; Path=/board; Max-Age=0; Secure; SameSite=Lax";
    } catch { f.submit(); }
  });

  // Interested without a reload, as votes; the form still works on its own
  document.addEventListener("submit", async e => {
    const f = e.target.closest(".ribform");
    if (!f) return;
    e.preventDefault();
    const b = f.querySelector(".ribbon"), n = b.querySelector("span");
    const on = !b.classList.contains("on");
    const count = Math.max(0, (Number(n.textContent) || 0) + (on ? 1 : -1));
    b.classList.toggle("on", on);
    b.classList.toggle("zero", !on && !count);
    b.setAttribute("aria-pressed", String(on));
    b.setAttribute("aria-label", on ? T("Not interested anymore") : T("I'm interested"));
    b.title = on ? T("In your Picked. Press to remove.") : T("Save to Picked: show others you are interested");
    n.textContent = count ? String(count) : "+";
    b.classList.remove("bump"); void b.offsetWidth; b.classList.add("bump");
    say(on ? "interested" : "uninterested");
    try {
      const r = await fetch(f.action, { method: "POST", body: new FormData(f), redirect: "follow" });
      if (new URL(r.url).pathname === "/board/signin") location.href = r.url;
      document.cookie = "zb_ok=; Path=/board; Max-Age=0; Secure; SameSite=Lax";
    } catch { f.submit(); }
  });

  // Helpful without a reload, as votes; the form still works on its own
  document.addEventListener("submit", async e => {
    const f = e.target.closest(".hpf");
    if (!f) return;
    e.preventDefault();
    const b = f.querySelector(".hp"), t = [...b.childNodes].reverse().find(x => x.nodeType === 3);
    const next = ZB.helpfulNext(b.getAttribute("aria-pressed") === "true", Number((b.textContent.match(/(\d+)\s*$/) || [0, 0])[1]));
    b.setAttribute("aria-pressed", String(next.pressed));
    b.setAttribute("aria-label", next.label);
    if (t) t.textContent = next.text;
    b.classList.remove("bump"); void b.offsetWidth; b.classList.add("bump");
    try {
      const r = await fetch(f.action, { method: "POST", body: new FormData(f), redirect: "follow" });
      if (new URL(r.url).pathname === "/board/signin") location.href = r.url;
    } catch { f.submit(); }
  });

  // To review and the drafts page act in the background: each card (or
  // draft, or ZyperBot's step) shows its own result, and several can run at
  // once. The forms still work on their own; index.js answers these as JSON
  const IBX = ".ibx, .zbrow";
  document.addEventListener("submit", async e => {
    const f = e.target, sub = e.submitter;
    const drafts = f.matches(".drafts");
    const cards = drafts ? String(sub && sub.value || "").replace(/^\w+:/, "").split(",").map(id => document.getElementById("draft" + id)).filter(Boolean)
      : [f.closest(IBX)].filter(Boolean);
    if (!cards.length) return;
    e.preventDefault();
    if (cards.some(c => c.classList.contains("busy"))) return;
    const body = new FormData(f);
    if (sub && sub.name) body.append(sub.name, sub.value);
    for (const c of cards) { c.classList.add("busy"); c.setAttribute("aria-busy", "true"); c.querySelectorAll(":scope > .ibres").forEach(x => x.remove()); }
    let code = null, ok = false;
    try {
      const r = await fetch(f.action, { method: "POST", body, headers: { "x-zb-async": "1" } });
      const j = r.ok && /json/.test(r.headers.get("content-type") || "") ? await r.json() : null;
      if (j && /^\/board\/signin/.test(j.to || "")) { location.href = j.to; return; }
      code = j && j.ok; ok = !!j && !/^not-/.test(code || "");
    } catch {}
    for (const c of cards) {
      c.classList.remove("busy"); c.removeAttribute("aria-busy");
      const res = document.createElement("p");
      res.className = ok ? "ibres" : "ibres warn"; res.setAttribute("role", "status");
      res.textContent = ok ? SAY[code] || T("Done.") : SAY[code] || T("It did not go through. Try again.");
      c.append(res);
      if (ok) { c.classList.add("did"); c.querySelectorAll("details[open]").forEach(d => d.open = false); }
    }
    if (ok) hop();
  });

  // Zyper blinks at rest, every three to six seconds (zyper-blink-gap), as
  // on the File Transfer page; he shuts his eyes while a code is typed
  const ms = n => parseFloat(getComputedStyle(document.documentElement).getPropertyValue("--t-" + n)) || 0;
  const still = matchMedia("(prefers-reduced-motion: reduce)").matches;
  for (const zy of document.querySelectorAll(".zy")) {
    if (still) break;
    const blink = () => {
      if (!zy.classList.contains("tilt") && !zy.classList.contains("typing")) { zy.classList.add("shut"); setTimeout(() => zy.classList.remove("shut"), ms("zyper-blink") || 134); }
      setTimeout(blink, (ms("zyper-blink-gap") || 3000) * (1 + Math.random()));
    };
    setTimeout(blink, (ms("zyper-blink-gap") || 3000) * (1 + Math.random()));
  }
  const code = document.getElementById("code"), gz = document.querySelector(".gatehead .zy");
  if (code && gz) {
    code.addEventListener("focus", () => gz.classList.add("shut", "typing"));
    code.addEventListener("blur", () => gz.classList.remove("shut", "typing"));
  }

  // A form sent once: its button says so and takes no second press
  // The board's finder: a changed select shows its list at once
  const finder = document.querySelector("form.finder");
  if (finder) finder.querySelectorAll("select").forEach(x => x.addEventListener("change", () => finder.requestSubmit ? finder.requestSubmit() : finder.submit()));
  // The language switch: a pick changes the page at once, no button needed
  for (const x of document.querySelectorAll("select[data-autosubmit]")) {
    const f = x.form, b = f.querySelector("[data-nojs]");
    if (b) b.hidden = true;
    x.addEventListener("change", () => f.submit());
  }

  // Email sign-in: Cloudflare's human check runs when Send is pressed, out of
  // sight; only if it needs a click does it open, in a popup over the page
  const hf = document.querySelector("form[data-human]");
  if (hf) {
    const dlg = document.querySelector("dialog.human"), box = dlg.querySelector(".human-box");
    const err = dlg.querySelector("[data-human-err]"), tok = hf.querySelector("[name=cf-turnstile-response]");
    const btn = hf.querySelector("button:not([type=button])");
    let wid = null, tries = 0;
    const idle = () => btn.removeAttribute("aria-busy");
    const fail = () => { err.hidden = false; if (!dlg.open) dlg.showModal(); idle(); };
    dlg.querySelector("[data-human-close]").addEventListener("click", () => { dlg.close(); idle(); if (wid !== null) window.turnstile.reset(wid); });
    dlg.addEventListener("cancel", idle);
    const run = () => {
      if (!window.turnstile) { if (++tries > 40) return fail(); return setTimeout(run, 150); }
      err.hidden = true;
      if (wid === null) wid = window.turnstile.render(box, {
        sitekey: hf.dataset.human, execution: "execute", appearance: "interaction-only", size: "flexible", "response-field": false,
        callback: t => { tok.value = t; if (dlg.open) dlg.close(); hf.submit(); },
        "before-interactive-callback": () => { if (!dlg.open) dlg.showModal(); },
        "error-callback": fail, "timeout-callback": fail, "expired-callback": () => { tok.value = ""; },
      });
      window.turnstile.execute(box);
    };
    hf.addEventListener("submit", e => {
      if (tok.value) return;
      e.preventDefault();
      btn.setAttribute("aria-busy", "true");
      run();
    });
  }

  document.addEventListener("submit", e => {
    const b = e.target.querySelector("button[type=submit], button:not([type])");
    if (b && !e.defaultPrevented) setTimeout(() => b.setAttribute("aria-busy", "true"), 0);
  });

  // One-line messages (DESIGN.md 11.8): the action's word, held for
  // hold-short and gone in fade-out, while Zyper in the header hops
  const SAY = {
    voted: T("Voted. You follow it now."), unvoted: T("Vote taken back."), followed: T("Following. You hear when it moves."), unfollowed: T("Not following now."),
    commented: T("Comment posted."), claimed: T("It's yours. Put the PR line in your PR."), asked: T("Asked. A maintainer OKs it once the design is agreed."),
    approved: T("Approved. The work can start."), joined: T("You joined the work."), interested: T("Saved to Picked. Others see you are interested."), uninterested: T("Unmarked."), still: T("Thanks. The 14 days start again."), letgo: T("It's open for others again."),
    ended: T("The claim ended."), declined: T("Not yet: the design comes first."), edited: T("Saved."), saved: T("Saved."), "not-version": T("Not a version. Type it as 1.1.3."), "commented-no-pics": T("Commented. Its pictures or video did not save: that is a day's uploads."), "not-done": T("It could not run now. The draft still waits; see why on it."), accepted: T("Accepted. It's on the board."), linked: T("Linked. The item shows the pull request now."), noitem: T("No item with that number on the board."), dismissed: T("Set aside."),
    closed: T("Closed. The reporter sees why."), merged: T("Merged. Votes and followers moved."), hidden: T("Hidden."), "hidden-comment": T("Comment hidden."),
    blocked: T("Hidden and blocked."), picture: T("Picture added."), video: T("Video added."), logs: T("Logs added. Thank you."), "asked-reporter": T("Asked. You hear when they answer."), "review-again": T("ZyperBot reviews it again in the next 15 minutes."), undone: T("Undone. It is back in To review."), "not-undone": T("Not undone: it changed since ZyperBot's step."), "taken-down": T("Taken down. You can open it again for 30 days."), "close-asked": T("Asked. A maintainer decides."), reopened: T("Open again."), kept: T("Kept open."),
    works: T("Thanks for testing it."), broken: T("Sent to the developers."), sent: T("Sent."), name: T("Name saved."), "not-name": T("That name is the Board's own. Pick another."),
    "messages-on": T("Messages on."), "messages-off": T("Messages off."), copied: T("Copied."),
  };
  const headZy = document.querySelector(".bbar .zy");
  function hop() {
    if (!headZy || still) return;
    headZy.classList.remove("hop"); void headZy.offsetWidth; headZy.classList.add("hop");
    setTimeout(() => headZy.classList.remove("hop"), (ms("zyper-hop") || 280) + (ms("hold-zyper-open") || 80) + 40);
  }
  let toastT = 0;
  function say(code) {
    const text = SAY[code]; if (!text) return;
    let t = document.querySelector(".toast");
    if (!t) { t = document.createElement("div"); t.className = "toast"; t.setAttribute("role", "status"); document.body.append(t); }
    t.innerHTML = '<svg class="px" viewBox="0 0 7 7" aria-hidden="true" shape-rendering="crispEdges"><path fill="currentColor" d="M6 0h1v1h-1zM5 1h2v1h-2zM0 2h1v1h-1zM4 2h2v1h-2zM0 3h2v1h-2zM3 3h2v1h-2zM1 4h3v1h-3zM2 5h1v1h-1z"/></svg><span></span>';
    t.querySelector("span").textContent = text;
    t.classList.remove("out"); t.classList.add("in");
    clearTimeout(toastT);
    toastT = setTimeout(() => { t.classList.add("out"); }, ms("hold-short") || 1600);
    hop();
  }
  const ok = (document.cookie.match(/(?:^|; )zb_ok=([\w-]+)/) || [])[1];
  if (ok) { document.cookie = "zb_ok=; Path=/board; Max-Age=0; Secure; SameSite=Lax"; say(ok); }
  ZB.say = say;

  // Copy buttons (the line a developer puts in a PR)
  document.addEventListener("click", async e => {
    const b = e.target.closest("[data-copy]");
    if (!b) return;
    try { await navigator.clipboard.writeText(b.getAttribute("data-copy")); b.textContent = T("Copied"); say("copied"); setTimeout(() => { b.textContent = T("Copy"); }, ms("hold-short") || 1600); } catch {}
  });

  // The waiting page: once the link was opened in another tab, carry on here
  const wait = document.querySelector("[data-wait]");
  if (wait) {
    const go = wait.getAttribute("data-wait") || "/board";
    const tick = async () => {
      try { if ((await (await fetch("/board/api/me", { cache: "no-store" })).json()).signedIn) { location.href = go; return; } } catch {}
      setTimeout(tick, 3000);
    };
    setTimeout(tick, 3000);
  }

  // Videos are made smaller here before they go: 60 seconds at most, 1280
  // px on the long side, about 1.5 Mbit/s, an MP4 with nothing about the
  // phone in it. The encoder is the browser's own (WebCodecs); the part of
  // Mediabunny that drives it loads only now. Null: this browser cannot.
  async function shrink(file, progress, ctl) {
    if (typeof VideoEncoder !== "function") return null;
    let mb;
    const lib = "/board/vendor/video.mjs";
    try { mb = await import(/* @vite-ignore */ lib); } catch { return null; }
    const input = new mb.Input({ formats: [mb.MP4, mb.QTFF, mb.WEBM, mb.MATROSKA], source: new mb.BlobSource(file) });
    try {
      const track = await input.getPrimaryVideoTrack();
      if (!track) return null;
      const long = await input.computeDuration() > 60;
      const [width, height] = ZB.videoSize(track.displayWidth, track.displayHeight);
      const target = new mb.BufferTarget();
      const output = new mb.Output({ format: new mb.Mp4OutputFormat({ fastStart: "in-memory" }), target });
      const conv = await mb.Conversion.init({ input, output, tracks: "primary", tags: {},
        video: { width, height, fit: "contain", forceTranscode: true, quality: new mb.Quality({ bitrate: 1500000 }) },
        audio: { quality: new mb.Quality({ bitrate: 96000 }) },
        ...(long ? { trim: { start: 0, end: 60 } } : {}) });
      if (!conv.isValid) return null;
      ctl.cancel = () => { ctl.cancelled = true; conv.cancel(); };
      conv.onProgress = progress;
      await conv.execute();
      return { file: new File([target.buffer], file.name.replace(/\.[^.]*$/, "") + ".mp4", { type: "video/mp4" }), long };
    } catch { return ctl.cancelled ? { cancelled: true } : null; }
    finally { input.dispose(); }
  }
  // One video at a time: progress in the given line, Cancel beside it, and
  // the form's buttons wait. Gives the file to send, or null (with a reason said)
  async function prepare(file, say, cancelBtn, form) {
    const ctl = {}, buttons = [...form.querySelectorAll("button[type=submit], button:not([type])")];
    buttons.forEach(b => { b.disabled = true; });
    cancelBtn.hidden = false;
    cancelBtn.onclick = () => ctl.cancel && ctl.cancel();
    say(T("Making the video smaller…"));
    try {
      const out = await shrink(file, p => say(`${T("Making the video smaller…")} ${Math.round(p * 100)}%`), ctl);
      if (out && out.cancelled) return { note: T("Video taken off.") };
      if (out && out.file.size > 25 * 1024 * 1024) return { note: T("That video is still over 25 MB. Try a shorter clip.") };
      if (out) return { file: out.file, note: out.long ? T("Kept the first 60 seconds.") : "" };
      if (ZB.asIs(file)) return { file, note: "" };
      return { note: T("Your browser cannot make this video smaller. Try a shorter clip, or Chrome, Edge, Safari or Firefox.") };
    } finally {
      buttons.forEach(b => { b.disabled = false; });
      cancelBtn.hidden = true;
    }
  }

  // The comment box: each chosen picture as a thumbnail you can take off,
  // the video made smaller first. The file input itself holds what is kept,
  // so the form sends it; a second choice adds to the first.
  const pics = document.getElementById("cpics");
  const thumbs = document.querySelector("[data-thumbs]"), pcount = document.querySelector("[data-pcount]");
  if (pics && thumbs && pcount && typeof DataTransfer === "function") {
    const form = pics.form, cancelBtn = form.querySelector("[data-vcancel]");
    let urls = [], kept = [], note = "", busy = false;
    const set = list => { kept = list; const dt = new DataTransfer(); list.forEach(f => dt.items.add(f)); pics.files = dt.files; draw(); };
    const draw = () => {
      urls.forEach(u => URL.revokeObjectURL(u));
      urls = kept.map(f => URL.createObjectURL(f));
      thumbs.hidden = !kept.length;
      thumbs.innerHTML = kept.map((f, i) => ZB.isVideoFile(f)
        ? `<span class="thumb vid"><video src="${urls[i]}" muted preload="metadata" aria-label="${esc(T("Your video"))}"></video><button type="button" class="x" aria-label="${esc(T("Take the video off"))}" data-drop="${i}">×</button></span>`
        : `<span class="thumb"><img src="${urls[i]}" alt="${esc(T("Picture {n}", { n: i + 1 }))}"><button type="button" class="x" aria-label="${esc(T("Take picture {n} off", { n: i + 1 }))}" data-drop="${i}">×</button></span>`).join("");
      const v = kept.filter(ZB.isVideoFile).length;
      pcount.textContent = [ZB.picCount(kept.length - v, v), note].filter(Boolean).join(". ");
    };
    pics.addEventListener("change", async () => {
      const chosen = [...pics.files];
      const vids = chosen.filter(ZB.isVideoFile), shots = chosen.filter(f => !ZB.isVideoFile(f));
      // One video a comment, and one being made smaller at a time
      const hasVideo = busy || kept.some(ZB.isVideoFile);
      note = vids.length && (hasVideo || vids.length > 1) ? T("A comment can have 1 video.") : "";
      set(ZB.keepPics([...kept, ...shots], -1));
      if (busy) { pcount.textContent = T("Making the video smaller…"); return; }
      if (!vids.length || hasVideo || !cancelBtn) return;
      busy = true;
      let r;
      try { r = await prepare(vids[0], t => { pcount.textContent = t; }, cancelBtn, form); } finally { busy = false; }
      note = r.note;
      set(ZB.keepPics(r.file ? [...kept, r.file] : kept, -1));
    });
    thumbs.addEventListener("click", e => { const b = e.target.closest("[data-drop]"); if (b) { note = ""; set(ZB.keepPics(kept, Number(b.dataset.drop))); } });
  }

  // The item's upload: a video is made smaller before Upload sends it
  const one = document.querySelector("form[data-media] input[type=file]");
  if (one && typeof DataTransfer === "function") {
    const form = one.form, state = form.querySelector("[data-vstate]"), cancelBtn = form.querySelector("[data-vcancel]");
    one.addEventListener("change", async () => {
      const f = one.files[0];
      if (!f || !ZB.isVideoFile(f) || !state || !cancelBtn) return;
      const r = await prepare(f, t => { state.textContent = t; }, cancelBtn, form);
      const dt = new DataTransfer();
      if (r.file) dt.items.add(r.file);
      one.files = dt.files;
      state.textContent = r.file ? [T("Ready: {mb} MB", { mb: (r.file.size / 1048576).toFixed(1) }), r.note].filter(Boolean).join(". ") : r.note;
    });
  }
})();
