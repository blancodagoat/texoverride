"""Warns before a FiveM or GTA update stops the plugin working. Run daily by .github/workflows/watch.yml.

    python tools/watch_fivem.py [report.md]

What the plugin needs is read out of its own source, so this list cannot go stale:
  1. every game build in FiveM's source has an FX_ASI_BUILD line in texoverride.rc. Without one,
     FiveM refuses the plugin, and a plugin that never loads cannot update itself.
  2. every FiveM function the plugin looks up by name is still in production, beta and canary.
  3. every byte pattern the plugin took from FiveM is still the one FiveM uses.

It cannot prove a new build works. That still takes one session in game.
Exit code: 0 all fine, 1 something changed, 2 the check itself could not run. Standard library only.
"""
import hashlib, lzma, os, re, struct, sys, time, urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
API = "https://api.github.com/repos/citizenfx/fivem/contents/code/"
WAITS = (10, 30, 60, 120)    # a busy server is not news; only fail once it has been down for minutes
CDN = "https://cfx-content.akamaized.net/updates"
CHANNELS = ("production", "beta", "canary")
STREAMING = "components/gta-streaming-five/src/"
PATTERN_FILES = [STREAMING + f for f in ("Streaming.cpp", "LoadStreamingFile.cpp", "PatchTattooSort.cpp",
                                         "PatchExtendedBudgeting.cpp", "EntitySystem.cpp")]
PATTERN_FILES.append("components/rage-graphics-five/src/grcTexture.cpp")
# Found by us, never in FiveM's source, so there is nothing to compare them with. Dev builds only.
OUR_PATTERNS = {"limits_watch.cpp PAT_SIZE", "limits_watch.cpp PAT_RANGE"}


def get(url, headers=False, send=()):
    for wait in WAITS + (None,):
        try:
            with urllib.request.urlopen(urllib.request.Request(url, headers={"User-Agent": "Mozilla/5.0", **dict(send)}), timeout=60) as r:
                return r.headers if headers else r.read()
        except OSError as e:
            code = getattr(e, "code", 500)
            if wait is None or (code < 500 and code not in (403, 408, 429)):
                raise RuntimeError(f"{url}: {e}") from e
            print(f"{url}: {e}, trying again in {wait}s")
            time.sleep(wait)


def fivem_source(path):
    """A file from FiveM's repository. Through the API, because raw.githubusercontent.com turns away
    GitHub's own runners when it is busy, and the API gives a run with a token its own allowance."""
    send = {"Accept": "application/vnd.github.raw+json"}
    if os.environ.get("GH_TOKEN"):
        send["Authorization"] = "Bearer " + os.environ["GH_TOKEN"]
    return get(API + path, send=send).decode("utf-8", "replace")


def blob(sha):
    """A file from FiveM's update server, by the SHA-256 its manifest gives."""
    sha = sha.lower()
    data = lzma.decompress(get(f"{CDN}/{sha[:2]}/{sha[2:4]}/{sha}.xz"))
    if hashlib.sha256(data).hexdigest() != sha:
        raise RuntimeError(f"{sha} arrived damaged")
    return data


def exports(d):
    """The names a 64-bit DLL exports."""
    u16 = lambda o: struct.unpack_from("<H", d, o)[0]
    u32 = lambda o: struct.unpack_from("<I", d, o)[0]
    pe = u32(0x3C)
    if d[pe:pe + 4] != b"PE\0\0" or u16(pe + 24) != 0x20B:
        raise RuntimeError("not a 64-bit DLL")
    table = pe + 24 + u16(pe + 20)
    secs = [struct.unpack_from("<IIII", d, table + 40 * i + 8) for i in range(u16(pe + 6))]

    def off(rva):
        for vsize, va, rsize, raw in secs:
            if va <= rva < va + max(vsize, rsize):
                return raw + rva - va
        raise RuntimeError("address outside every section")

    x = off(u32(pe + 24 + 112))
    names = off(u32(x + 32))
    out = set()
    for i in range(u32(x + 24)):
        o = off(u32(names + 4 * i))
        out.add(d[o:d.index(b"\0", o)].decode("ascii", "replace"))
    return out


def sources():
    return {p: p.read_text(encoding="utf-8") for p in sorted((ROOT / "src").rglob("*.cpp"))}


def wanted_exports(files):
    """{dll: names}. A mangled name belongs to the DLL named just before it in the file."""
    want = {}
    for text in files.values():
        dll = None
        for lit in re.findall(r'"([^"\n]+)"', text):
            if re.fullmatch(r"[\w-]+\.dll", lit):
                dll = lit.lower()
            elif re.match(r"\?\w+@", lit) and dll:
                want.setdefault(dll, set()).add(lit)
    return want


def wanted_patterns(files):
    """{name: "B2 01 ?"} from the PAT arrays."""
    out = {}
    for path, text in files.items():
        for name, body in re.findall(r"const short (PAT\w*)\[\] = \{([^}]+)\}", text):
            out[f"{path.name} {name}"] = " ".join("?" if b.strip() == "-1" else b.strip()[2:].upper() for b in body.split(","))
    return out


def game_builds(header):
    enum = re.search(r"enum Build[^{]*\{(.*?)\}", header, re.S)
    if not enum:
        raise RuntimeError("FiveM's list of game builds moved; look at CrossBuildRuntime.h")
    # 2189 is where FiveM starts asking for the stamp
    return {n: int(b) for n, b in re.findall(r"(\w+)\s*=\s*(\d{4,})", enum[1]) if int(b) >= 2189}


def check():
    files, found = sources(), []
    exps, pats = wanted_exports(files), wanted_patterns(files)
    if sum(map(len, exps.values())) < 15 or len(pats) < 6:
        raise RuntimeError("could not read the plugin's own needs out of src/; fix this script")

    stamped = {int(b) for b in re.findall(r"^FX_ASI_BUILD (\d+)", (ROOT / "texoverride.rc").read_text(encoding="utf-8"), re.M)}
    builds = game_builds(fivem_source("client/shared/CrossBuildRuntime.h"))
    if not builds:
        raise RuntimeError("FiveM's list of game builds came back empty; look at CrossBuildRuntime.h")
    print("game builds:", builds)
    for name, build in builds.items():
        if build not in stamped:
            found.append(f"**New game build {build}** ({name}). FiveM will refuse the plugin there. Add "
                         f"`FX_ASI_BUILD {build}` to `texoverride.rc`, test it in game once, and release before servers switch.")

    theirs = " ".join(re.sub(r"\s+", " ", fivem_source(f)) for f in PATTERN_FILES).upper()
    for name, pat in pats.items():
        if name not in OUR_PATTERNS and pat not in theirs:
            found.append(f"**Pattern changed:** `{name}` (`{pat}`) is no longer in FiveM's source, so the game code it finds has probably moved.")
    ours = sorted(OUR_PATTERNS & pats.keys())
    print(len(pats) - len(ours), "patterns compared, not in FiveM's source:", ", ".join(ours) or "none")

    seen = {}
    for chan in CHANNELS:
        head = get(f"{CDN}/heads/fivereborn/{chan}", headers=True)
        manifest = blob_or_plain(head["x-amz-meta-branch-manifest"]).decode("utf-8", "replace")
        listed = {n.lower(): s for n, s in re.findall(r'<ContentFile Name="([^"]+)"[^>]*? SHA256Hash="([0-9A-Fa-f]{64})"', manifest)}
        if not listed:
            raise RuntimeError(f"the {chan} file list came back empty")
        for dll, names in sorted(exps.items()):
            if dll not in listed:
                found.append(f"**{chan}:** `{dll}` is gone.")
                continue
            sha = listed[dll]
            if sha not in seen:
                seen[sha] = exports(blob(sha))
            for n in sorted(names - seen[sha]):
                found.append(f"**{chan}:** `{dll}` no longer has `{n}`.")
        print(chan, head["x-amz-meta-branch-version"], "checked")
    return found


def blob_or_plain(sha):
    try:
        return blob(sha)
    except (RuntimeError, lzma.LZMAError):
        sha = sha.lower()
        return get(f"{CDN}/{sha[:2]}/{sha[2:4]}/{sha}")


def main():
    try:
        found = check()
    except Exception as e:
        print(f"could not check: {type(e).__name__}: {e}")
        return 2
    if not found:
        print("all fine")
        return 0
    report = "FiveM or GTA changed something the plugin depends on.\n\n" + "\n".join("- " + f for f in found) + "\n"
    print(report)
    if len(sys.argv) > 1:
        Path(sys.argv[1]).write_text(report, encoding="utf-8", newline="\n")
    return 1


if __name__ == "__main__":
    sys.exit(main())
