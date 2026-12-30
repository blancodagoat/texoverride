// The website's log checker. node tools/test_check_log.js [built site folder]
// With the folder it also checks that every page the checker links to exists.
const assert = require("assert"), fs = require("fs"), path = require("path");
const root = path.join(__dirname, "..");
const { analyze, find, RULES } = require("../site/docs/check-log.js");

const line = (level, cat, msg) => `[05:31:53] [${level}] [${cat}] ${msg}`;
const HEAD = line("INFO", "CORE", "texoverride 0.8.30 initializing (2026-12-28, build 3889)");
const log = (...l) => [HEAD, ...l].join("\r\n");
const good = [line("INFO", "SCAN", "Loaded 2 override(s) in 0.0s"), line("INFO", "CLAIM", "Claimed 2 base-slot override(s): 2 direct, 0 occupied-slot takeover, 0 waiting for target, 0 rejected")];
const titles = (t) => analyze(t).findings.map((f) => f.title);

// 1. every rule still matches something the plugin writes
const src = fs.readdirSync(path.join(root, "src"), { recursive: true }).filter((f) => f.endsWith(".cpp"))
  .map((f) => fs.readFileSync(path.join(root, "src", f), "utf8")).join("\n");
for (const r of RULES) assert(src.includes(r.says), "the plugin no longer writes: " + r.says);
for (const s of ["Loaded %d override(s)", "Claimed %d base-slot override(s)", "Heartbeat (beat %d): %d held, %d contested",
  "Texture pool is %.0f%% full", "Texture pool: %.1f GB of %.1f GB in use (%.0f%%)", "LOADED: %s from your file", "Update available: ",
  " installed; takes effect on next", " initializing (%s, build %d)"]) assert(src.includes(s), "the plugin no longer writes: " + s);

// 2. a healthy log
let r = analyze(log(...good, line("DEBUG", "CLAIM", "LOADED: sultan.yft from your file (1.0 MB texture, 0.0 MB virtual with dependencies)")));
assert(r.ok && r.verdict === "No problems found");
assert.deepStrictEqual(r.facts.find((f) => f[0] === "Seen in game"), ["Seen in game", "1"]);

// 3. each kind of trouble, with the right file name
const one = (level, cat, msg) => analyze(log(...good, line(level, cat, msg))).findings[0];
assert.deepStrictEqual(one("WARN", "SCAN", "SKIP my pack/random.ydd - a .ydd belongs in a folder named after its collection").files, ["my pack/random.ydd"]);
assert.deepStrictEqual(one("WARN", "SCAN", "  HEAVY   21.3 MB  mp_m_freemode_01/jbib_diff_000_a_uni.ytd (likely 4K or uncompressed; shrink to fight texture loss)").files, ["mp_m_freemode_01/jbib_diff_000_a_uni.ytd"]);
assert.deepStrictEqual(one("WARN", "SCAN", "HUGE  sultan.ytd - 40.0 MB of graphics data (loaded; if crashing, shrink with CodeWalker)").files, ["sultan.ytd"]);
assert.deepStrictEqual(one("WARN", "SCAN", "QUARANTINED w_pi_sns_pistol.ytd - not loaded; delete _quarantine.txt in tex_overrides to try it again").files, ["w_pi_sns_pistol.ytd"]);
r = one("WARN", "VERIFY", "HALF INSTALLED: sultan.yft is yours but sultan_hi.yft is not, so the original model comes back up close");
assert(r.level === "bad" && r.files[0].includes("sultan_hi.yft"));
assert.strictEqual(one("ERROR", "CORE", "Streaming hook pattern NOT FOUND; plugin disabled for this session").title, "The plugin switched itself off");
assert.strictEqual(one("WARN", "CLAIM", "LOADED: a.ytd from the GAME file (handle 00000001); your file shows once the game reloads it, or after a restart").files[0], "a.ytd");

assert.strictEqual(one("INFO", "CORE", "STUTTER: 60 ms = FiveM 0 + game and scripts 12 + waiting for render 48 (usually 15.4). Main thread 16% busy, render thread 33%, texture memory 21% full, loading 0 before and 0 after, 4.7 MB read, 3129 page faults, 3171 files loaded, WHOLE PC 100% BUSY, another program may be the cause").title, "Your PC was too busy");
assert.strictEqual(one("WARN", "CLAIM", "LOADED: b.ytd from the GAME file, before yours was there (1.0 MB texture, 0.0 MB virtual with dependencies); your file shows once the game reloads it, or after a restart").files[0], "b.ytd");
assert.deepStrictEqual(one("WARN", "SCAN", "HUGE  my car.ytd - 40.0 MB of graphics data (loaded; if crashing, shrink with CodeWalker)").files, ["my car.ytd"]);
// a file that was still being copied: fine once it has loaded, a problem if it never does
const early = line("WARN", "SCAN", "NOT A GAME FILE big.ytd - no RSC7 header (export it with OpenIV, not a raw dump); not loaded");
const added = line("INFO", "LIVE", "LIVE-ADD: big.ytd <- tex_overrides/big.ytd (id=5 handle=00000007)");
assert(!titles(log(...good, early, added)).includes("Not a real game file"));
assert(titles(log(...good, added, early)).includes("Not a real game file"));

// 4. a server's file name cannot fake a finding
assert(analyze(log(...good, line("INFO", "COLLECTION", "Server file:       IGNORED SKIP x.ydr   [overridable, put yours in tex_overrides/]"))).ok);

// 5. texture memory: blame the player's files only when they are heavy, and use the last reading
const full = line("DEBUG", "AUDIT", "Texture pool: 11.3 GB of 10.3 GB in use (110%)");
assert(analyze(log(...good, full)).findings[0].text.includes("None of your files"));
assert(titles(log(...good, full)).includes("Texture memory was full"));
assert(!/lower|quality/i.test(analyze(log(...good, full)).findings[0].text));   // never worse graphics
assert(analyze(log(...good, full, full.replace("110%", "40%"))).ok);

// 6. empty folder, no server, wrong file
assert(titles(log(line("INFO", "SCAN", "Loaded 0 override(s) in 0.0s"))).includes("No files found"));
assert.strictEqual(analyze(log(good[0])).verdict, "The log ends too early to tell");
assert.strictEqual(analyze("hello").verdict, "This is not a texoverride log");
assert.strictEqual(analyze("Unable to load x.asi - this ASI plugin does not claim to support game build 3889.").verdict, "FiveM refused the plugin");
assert.strictEqual(analyze("").verdict, "This is not a texoverride log");

// 7. look up
assert.strictEqual(find(["Sultan.yft", "x"], "sult").length, 1);
assert.strictEqual(find(["Sultan.yft", "x"], " ").length, 0);

// 8. links
if (process.argv[2]) {
  const js = fs.readFileSync(path.join(root, "site/docs/check-log.js"), "utf8");
  const links = [...js.matchAll(/link: "([^"]+)"/g)].map((m) => m[1]);
  assert(links.length > 5);
  for (const l of links) {
    const [file, frag] = l.split("#");
    const page = fs.readFileSync(path.join(process.argv[2], "docs", file), "utf8");
    if (frag) assert(page.includes(`id="${frag}"`), "no such heading: " + l);
  }
}
console.log("check-log: all groups passed");
