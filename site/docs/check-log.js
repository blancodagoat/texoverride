// Reads a texoverride.log in the browser and says what is wrong in plain words. Nothing is sent
// anywhere. tools/test_check_log.js runs this file too, and checks every "says" text is still
// something the plugin writes, so a reworded log line cannot quietly break a rule.
(function (root) {
  "use strict";

  // level: bad = it did not work, warn = worth fixing, note = normal but good to know.
  // says:  the part of the log line that never changes. file: where the file name sits in it.
  var RULES = [
    { level: "bad", says: "plugin disabled for this session", title: "The plugin switched itself off",
      text: "It could not start safely, usually because the game or FiveM changed. Install the newest version. If you already have it, post this log in the Discord." },
    { level: "bad", says: "The plugin folder path is too long", title: "The folder path is too long",
      text: "Move FiveM to a folder with a shorter path." },
    { level: "bad", says: "Streaming manager pattern NOT FOUND", title: "The plugin cannot hold on to your files",
      text: "Files load, but the server can take them back. This happens after a game update. Install the newest version." },
    { level: "bad", says: "QUARANTINED ", file: /QUARANTINED (.+?) - not loaded/, title: "Skipped after a crash",
      text: "The game crashed while handling these, so they are left out. They may be innocent. To try again, delete _quarantine.txt in tex_overrides." },
    { level: "bad", says: "NOT A GAME FILE ", file: /NOT A GAME FILE (.+?) - no RSC7/, title: "Not a real game file",
      text: "These were exported the wrong way. Export them again with OpenIV." },
    { level: "bad", says: "UNREADABLE ", file: /UNREADABLE (.+?) - cannot open/, title: "Could not be opened",
      text: "Another program may have the file open, or Windows does not let you read it. Copy it in again." },
    { level: "bad", says: "SKIP ", file: /SKIP (.+?) - /, title: "In the wrong place, or named wrong",
      text: "These were not loaded. Clothes go in a folder named after their collection. Cars, weapons and props go straight into tex_overrides.",
      link: "replacing-files.html", linkText: "Where each file goes" },
    { level: "bad", says: "HALF INSTALLED: ", file: /HALF INSTALLED: (\S+)/, detail: /HALF INSTALLED: (.+)/, title: "Half of the mod is missing",
      text: "The mod has more files than you put in. Copy the missing ones in too." },
    { level: "bad", says: "body skin / face overlay file(s) here", title: "Skin and face files cannot work here",
      text: "The game builds the body before the plugin can reach these. Use a FiveM mods folder package for them.",
      link: "cant-do.html", linkText: "What it can't do" },
    { level: "bad", says: "OVERRIDE-FAILED: ", file: /OVERRIDE-FAILED: (\S+)/, title: "The game refused these files",
      text: "Restart FiveM once. If they are still listed, export them again." },
    { level: "warn", says: "from the GAME file", file: /LOADED: (.+?) from the GAME file/, title: "The game was faster",
      text: "The game loaded its own copy before yours was ready. Restart FiveM and look again." },
    { level: "warn", says: "HUGE  ", file: /HUGE\s+(.+?) - /, title: "Very large files",
      text: "Over 32 MB each. If your game crashes, shrink these first.", link: "textures-and-budget.html", linkText: "How to shrink a texture" },
    { level: "warn", says: "likely 4K or uncompressed", file: /HEAVY\s+[\d.]+ MB\s+(.+?\.\w+) \(/, title: "Heavy textures",
      text: "These use a lot of texture memory. Make them smaller if textures go blurry or vanish.", link: "textures-and-budget.html", linkText: "How to shrink a texture" },
    { level: "warn", says: "DUPLICATE ", file: /DUPLICATE (.+?) - /, title: "The same file twice",
      text: "Two folders hold the same file, so only one copy is used. To choose which, put _override at the end of that folder's name." },
    { level: "warn", says: "restart FiveM to claim", file: /Live reload: (.+?) is already loaded/, title: "Needs a restart",
      text: "You added these while playing and the server already uses the name. Restart FiveM." },
    { level: "warn", says: "restart FiveM to use this copy", file: /Live reload: (.+?) is already loaded/, title: "Needs a restart",
      text: "You added another copy of a file that was already in use. Restart FiveM." },
    { level: "warn", says: "has no readable presets", file: /Placement: (.+?) has no/, title: "Tattoo file could not be read",
      text: "The .xml has no tattoos in it that the plugin understands.", link: "tattoos.html", linkText: "Tattoo guide" },
    { level: "warn", says: "too few to work out the layout", file: /Placement: (.+?) has only/, title: "Tattoo file is too short",
      text: "Use the whole overlays.xml, not only the tattoos you changed.", link: "tattoos.html", linkText: "Tattoo guide" },
    { level: "warn", says: "is not auto, game, or a number", title: "texture_budget is not set right",
      text: "In _settings.txt, write auto, game, or a number from 1 to 48." },
    { level: "warn", says: "which is not a key I know", title: "hide_overlay has an unknown key",
      text: "In _settings.txt, use printscreen, f1 to f12, a letter or a digit." },
    { level: "warn", says: "not installed", title: "An update did not install",
      text: "Download texoverride.asi from the releases page and replace the old one by hand." },
    { level: "warn", says: "Failed to download update", title: "An update did not download",
      text: "Download texoverride.asi from the releases page and replace the old one by hand." },
    { level: "warn", says: "another program may be the cause", title: "Your PC was too busy",
      text: "The game stuttered while your whole processor was in use. Close other heavy programs while you play." },
    { level: "note", says: "DISABLED ", file: /DISABLED (.+?) - folder skipped/, title: "Switched off by you",
      text: "These folder names start with \"disabled\", so they are skipped." },
    { level: "note", says: "IGNORED ", file: /IGNORED (.+?) - /, title: "Files the plugin cannot use",
      text: "This is normal. The rest of the mod still loads." }
  ];

  var ORDER = { bad: 0, warn: 1, note: 2 };

  function last(text, re) {
    var m, found = null;
    var g = new RegExp(re.source, "g");
    while ((m = g.exec(text))) found = m;
    return found;
  }

  function analyze(text) {
    var out = { ok: false, verdict: "", facts: [], findings: [] };
    // FiveM's own log and the F8 console both carry this one, and people pick those by mistake.
    var refused = /does not claim to support game build (\d+)/.exec(text);
    var head = /texoverride (\d+\.\d+\.\d+) initializing(?: \(([\d-]+), build (\d+)\))?/.exec(text);
    if (!head) {
      if (refused) {
        out.verdict = "FiveM refused the plugin";
        out.findings.push({ level: "bad", title: "Your texoverride.asi is too old", files: [],
          text: "It does not support game build " + refused[1] + ". Replace texoverride.asi with the newest one.",
          link: "index.html#it-says-does-not-claim-to-support-game-build", linkText: "How to replace it" });
      } else {
        out.verdict = "This is not a texoverride log";
        out.findings.push({ level: "bad", title: "Wrong file", files: [],
          text: "Pick texoverride.log from FiveM.app\\plugins. If there is no such file, the plugin never started.",
          link: "index.html#it-says-couldnt-load-texoverrideasi", linkText: "The plugin will not load" });
      }
      return out;
    }

    var lines = text.split(/\r?\n/);
    RULES.forEach(function (rule) {
      var hits = lines.filter(function (l) {
        // file names can hold anything, so only trust the text after the [LEVEL] [CATEGORY] tags
        return l.indexOf(rule.says) !== -1 && /^\[[\d:]+\] \[\w+\] \[\w+\]/.test(l) && (!rule.file || rule.file.test(l));
      });
      // A file that was still being copied is read again when it is done, and then it does load.
      if (rule.says === "NOT A GAME FILE " || rule.says === "UNREADABLE ") hits = hits.filter(function (l) {
        var name = rule.file.exec(l)[1], after = lines.slice(lines.lastIndexOf(l) + 1);
        return !after.some(function (n) { return n.indexOf("LIVE-ADD: " + name + " ") !== -1 || n.indexOf("LIVE-TAKEOVER: " + name + " ") !== -1; });
      });
      if (!hits.length) return;
      var files = [];
      if (rule.file) hits.forEach(function (l) {
        var name = (rule.detail || rule.file).exec(l)[1];
        if (files.indexOf(name) === -1) files.push(name);
      });
      out.findings.push({ level: rule.level, title: rule.title, text: rule.text, files: files, link: rule.link, linkText: rule.linkText });
    });

    var loaded = last(text, /Loaded (\d+) override\(s\)/);
    var claimed = last(text, /Claimed (\d+) base-slot override\(s\)/);
    var held = last(text, /Heartbeat \(beat \d+\): (\d+) held, (\d+) contested/);
    var pool = last(text, /Texture pool(?: is (\d+)% full|: [\d.]+ GB of [\d.]+ GB in use \((\d+)%\))/);
    var fromYou = (text.match(/LOADED: .+? from your file/g) || []).length;
    var count = loaded ? Number(loaded[1]) : 0;

    if (/Update available: /.test(text) && !/ installed; takes effect on next/.test(text))
      out.findings.push({ level: "warn", title: "There is a newer version", files: [], text: "Replace texoverride.asi with the newest one, then test again." });
    if (loaded && count === 0)
      out.findings.push({ level: "bad", title: "No files found", files: [],
        text: "tex_overrides has nothing in it that the plugin can load. Put your files in FiveM.app\\plugins\\tex_overrides.",
        link: "replacing-files.html", linkText: "Where each file goes" });
    if (count > 0 && !claimed)
      out.findings.push({ level: "warn", title: "You never got into a server", files: [],
        text: "The plugin found your files, but the log ends before it could use them. Join a server, look at the item, then check the new log." });
    if (held && Number(held[2]) > 0)
      out.findings.push({ level: "warn", title: "Something keeps taking files back", files: [],
        text: held[2] + " of your files were being taken back by the server when the log ended. The plugin retakes them every second." });
    var full = pool ? Number(pool[1] || pool[2]) : 0;
    if (full >= 90) {
      var mine = /HEAVY\s+[\d.]+ MB/.test(text);
      out.findings.push({ level: "warn", title: "Texture memory was full", files: [],
        text: "It was at " + full + "%. Textures can go blurry or vanish. " + (mine
          ? "Shrink the heavy files listed here first."
          : "None of your files are heavy, so it is the game and the server. If your card has memory to spare, raise texture_budget in _settings.txt."),
        link: "textures-and-budget.html", linkText: "Textures and memory" });
    }
    out.findings.sort(function (a, b) { return ORDER[a.level] - ORDER[b.level]; });

    out.facts.push(["Plugin version", head[1]]);
    if (head[3]) out.facts.push(["Game build", head[3]]);
    if (loaded) out.facts.push(["Files found", String(count)]);
    if (claimed) out.facts.push(["Files in place", claimed[1]]);
    if (claimed && count) out.facts.push(["Seen in game", String(fromYou)]);
    if (pool) out.facts.push(["Texture memory", full + "% used"]);

    var bad = out.findings.filter(function (f) { return f.level === "bad"; }).length;
    var warn = out.findings.filter(function (f) { return f.level === "warn"; }).length;
    out.ok = !bad && !warn;
    out.verdict = bad ? (bad === 1 ? "Found 1 problem" : "Found " + bad + " problems")
      : warn ? (warn === 1 ? "It works, with 1 thing to look at" : "It works, with " + warn + " things to look at")
      : "No problems found";
    if (!bad && warn && !claimed) out.verdict = "The log ends too early to tell";
    if (out.ok) out.findings.push({ level: "note", title: "Still not seeing your item?", files: [],
      text: fromYou ? "The game did load files from you. Check that you are wearing or looking at the exact item you replaced."
        : "The game never needed your files in this session. Put the item on in game, or check that the file name matches the item you want to replace. You can look the name up below.",
      link: "reading-the-log.html", linkText: "Reading the log" });
    return out;
  }

  function find(lines, query) {
    var q = query.trim().toLowerCase();
    return q.length < 2 ? [] : lines.filter(function (l) { return l.toLowerCase().indexOf(q) !== -1; });
  }

  if (typeof module !== "undefined") { module.exports = { analyze: analyze, find: find, RULES: RULES }; return; }

  var $ = function (id) { return document.getElementById(id); };
  var drop = $("drop"), input = $("log-file"), search = $("log-search"), lines = [], timer;
  var LEVEL = { bad: "Problem", warn: "Look at this", note: "Good to know" };

  function el(tag, text, cls) {
    var e = document.createElement(tag);
    if (text) e.textContent = text;
    if (cls) e.className = cls;
    return e;
  }

  function show(result) {
    $("log-verdict").textContent = result.verdict;
    var facts = $("log-facts");
    facts.textContent = "";
    result.facts.forEach(function (f) {
      var row = el("div");
      row.append(el("dt", f[0]), el("dd", f[1]));
      facts.append(row);
    });
    var list = $("log-findings");
    list.textContent = "";
    result.findings.forEach(function (f) {
      var box = el("article", "", "finding finding-" + f.level);
      box.append(el("p", LEVEL[f.level], "finding-level"), el("h3", f.title), el("p", f.text));
      if (f.files.length) {
        var ul = el("ul");
        f.files.slice(0, 20).forEach(function (n) { var li = el("li"); li.append(el("code", n)); ul.append(li); });
        box.append(ul);
        if (f.files.length > 20) box.append(el("p", "and " + (f.files.length - 20) + " more"));
      }
      if (f.link) { var p = el("p"), a = el("a", f.linkText); a.href = f.link; p.append(a); box.append(p); }
      list.append(box);
    });
    $("log-result").hidden = false;
    search.value = "";
    lookUp();
    $("log-verdict").focus();
  }

  function lookUp() {
    var hits = find(lines, search.value), pre = $("log-lines");
    $("log-count").textContent = search.value.trim().length < 2 ? "" : hits.length > 100 ? "first 100 of " + hits.length.toLocaleString("en-US") + " lines" : hits.length + (hits.length === 1 ? " line" : " lines");
    pre.hidden = !hits.length;
    pre.firstElementChild.textContent = hits.slice(0, 100).join("\n");
  }

  function read(file) {
    if (!file) return;
    if (file.size > 200 * 1024 * 1024) { $("log-status").textContent = "That file is too big to be a texoverride log."; return; }
    $("log-status").textContent = "Reading " + file.name;
    file.text().then(function (text) {
      lines = text.split(/\r?\n/);
      $("log-status").textContent = file.name + ", " + lines.length.toLocaleString("en-US") + " lines";
      show(analyze(text));
    }).catch(function () {
      $("log-status").textContent = "Could not read that file. If FiveM is running, close it and try again.";
    });
  }

  drop.hidden = false;
  input.addEventListener("change", function () { read(input.files[0]); input.value = ""; });
  search.addEventListener("input", function () { clearTimeout(timer); timer = setTimeout(lookUp, 120); });
  // The whole page takes the drop: missing the box would otherwise make the browser open the log.
  document.addEventListener("dragover", function (e) { e.preventDefault(); drop.classList.add("over"); });
  document.addEventListener("dragleave", function (e) { if (!e.relatedTarget) drop.classList.remove("over"); });
  document.addEventListener("drop", function (e) { e.preventDefault(); drop.classList.remove("over"); read(e.dataTransfer.files[0]); });
})(this);
