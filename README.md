# texoverride

texoverride changes how clothes, tattoos, weapons and other textures look in GTA V on FiveM. Only you see
the change. You put files in one folder, and the game shows your versions instead of the
originals. It never edits the game's own files, and it never sends anything to the server.

Why this exists: FiveM's built-in ways of loading client mods cannot replace character clothing
textures. This plugin does it the same way servers do when they add their own clothes. It just
does it on your computer.

**Start here:** [Install](#install) &middot; [What you can replace](#what-you-can-replace) &middot; [Settings](#settings) &middot; [Expect bugs](#expect-bugs)

**Something is wrong:** [It will not load](#it-says-couldnt-load-texoverrideasi) &middot; [Game build not supported](#it-says-does-not-claim-to-support-game-build) &middot; [Textures gone or stuck blurry](#textures-gone-everything-stuck-on-low-detail) &middot; [Your antivirus flagged it](#why-your-antivirus-may-call-it-a-trojan) &middot; [Reading the log](#reading-the-log) &middot; [Check your log for you](https://blancodagoat.github.io/texoverride/docs/check-log.html)

**While you play:** [Changing files as the game runs](#changing-files-while-the-game-runs) &middot; [Keeping FiveM's text out of screenshots](#keeping-fivems-corner-text-out-of-screenshots) &middot; [Update check](#update-check) &middot; [Turning it off](#turning-it-off)

**About:** [How it works](#how-it-works) &middot; [Ban risk](#ban-risk-stated-plainly) &middot; [Limitations](#limitations) &middot; [Build](#build) &middot; [Credits](#credits) &middot; [Files](#files)

**Longer guides, in [docs/](docs/):** [replacing files, step by step](docs/replacing-files.md) &middot; [reading the log](docs/reading-the-log.md) &middot; [textures and the memory budget](docs/textures-and-budget.md) &middot; [how it works](docs/how-it-works.md) &middot; [antivirus](docs/antivirus.md) &middot; [building it yourself](docs/build.md)

## Expect bugs

This is a working proof of concept. It has worked in real play sessions, and it will still break
in ways nobody has hit yet. When it breaks, the log file is built to tell us why.

If something goes wrong, give your log to the [log checker](https://blancodagoat.github.io/texoverride/docs/check-log.html) first.
It names the problem and the fix, and the file stays on your computer.

Still stuck? Post in the [Discord](https://discord.gg/NHke2BwRA6) with two things:
what you expected to happen, and the contents of `plugins/texoverride.log`. That is usually
enough to fix it.

The log is safe to paste publicly. It never contains your Windows user name or anything else about
your computer.

## Install

1. Download `texoverride.zip` from [Releases](../../releases), or build it yourself (see
   [Build](#build)).
2. Open File Explorer, paste `%LOCALAPPDATA%\FiveM\FiveM.app\plugins` into the address bar, and
   press Enter.
3. Unzip the download into that folder. You get `texoverride.asi` and a `tex_overrides` folder
   that already has a folder made for every collection you can use, so you never have to guess a
   name or spell one. Empty folders you do not use cost nothing, so leave them or delete them.
4. Start FiveM.

Upgrading later? Download `texoverride.asi` on its own instead and replace just that one file. The
zip would not delete anything you put in `tex_overrides`, but there is no reason to unpack all
those folders a second time.

The plugin only works on servers that allow plugins. Some servers block them with a setting called
"pure mode". On those servers the plugin does nothing at all.

FiveM can also stay in pure mode after you leave one of those servers. It saves the setting and uses
it every time it starts, even when you then join a server that allows plugins. If the plugin stopped
working after you joined a pure mode server, and `texoverride.log` has stopped updating, close FiveM
and open `FiveM.app\CitizenFX.ini`. Find the line `PureLevel` and set it to `PureLevel=0`, then start
FiveM again.

## It says "Couldn't load texoverride.asi"

That message means Windows refused the file before a single line of the plugin ran, so there is no
`texoverride.log` to look at. Your game build is not the cause. Work down this list.

1. **Check the file size.** Right click `texoverride.asi`, open Properties, and compare it with the
   size printed in the release notes. If it does not match, the download is damaged and a fresh one
   fixes it.
2. **Check Smart App Control.** Windows Security, then App and browser control, then Smart App
   Control. It blocks unsigned files with no warning at all, it is separate from the antivirus,
   and antivirus exclusions do not apply to it. This has been the answer before. Be aware it can
   only be switched off, never back on without reinstalling Windows.
3. **Check for antivirus other than Windows Defender.** McAfee, Norton, Avast, AVG and Kaspersky
   all block unsigned files from loading into a game, silently, with nothing shown anywhere.
   McAfee has been the answer before too, and a trial version that came with the PC counts. Add
   `texoverride.asi` to its exclusions, or remove it, then restart FiveM.
4. **Test the file on its own.** Paste this into PowerShell:

   ```powershell
   Add-Type -Name W -Namespace N -MemberDefinition '[DllImport("kernel32", SetLastError=true)] public static extern IntPtr LoadLibrary(string p);'
   $p = "$env:LOCALAPPDATA\FiveM\FiveM.app\plugins\texoverride.asi"
   [N.W]::LoadLibrary($p)
   [Runtime.InteropServices.Marshal]::GetLastWin32Error()
   ```

   A first number that is not zero means the file loads fine on its own and something only blocks
   it inside the game, which points back at steps 2 and 3. A first number of zero means the second number
   is the Windows error code, and that names the cause.
5. **Check your pure mode setting.** Open `FiveM.app\CitizenFX.ini`. If it says `PureLevel=1` or
   `PureLevel=2`, set it to `PureLevel=0` and start FiveM again.

Still stuck after all five? Post in the [Discord](https://discord.gg/NHke2BwRA6), say the plugin
will not load, and bring your answers.

## It says "does not claim to support game build"

The full message in the F8 console reads like `this ASI plugin does not claim to support game
build 3889`. It means your copy of `texoverride.asi` is older than the game build FiveM is
running. Every release lists the builds it supports, and FiveM refuses a plugin whose list does not
include the current one.

This usually happens with texture packs that come with their own copy of `texoverride.asi`.
That copy is whatever version was current when the pack was made, and it does not update itself
because it never gets to load.

The fix is to replace the plugin, not the pack:

1. Close FiveM.
2. Download `texoverride.asi` from the latest [release](../../releases/latest).
3. Put it in `FiveM.app\plugins` in place of the old one.
4. Leave the pack's `tex_overrides` folder as it is. Its files work with the new plugin.
5. Start FiveM.

Do not try to edit the old file to add the build number. FiveM would load it, but you would be
running an old version with bugs that have since been fixed, some of which crashed the game.

If you make packs: leave `texoverride.asi` out and link to the releases page instead, so
nobody gets stuck on an old copy.

## What you can replace

Everything goes in the `tex_overrides` folder. Most files go straight in under their own name.
Clothes are the exception: they go in a subfolder named after the character they belong to.

You can put your own folders around all of that to keep packs apart. `clothingpack1/mp_f_freemode_01_female_heist/uppr_013_r.ydd`
loads the same as `mp_f_freemode_01_female_heist/uppr_013_r.ydd`; only the folder the file sits
in directly has to be the collection name. Weapons, props, animations and tattoo textures can go
in folders too. If two packs contain the same file, the first one found is used and the log says
`DUPLICATE` for the other.

To pick which pack wins those clashes, put `_override` at the end of its folder name. A file in
`feseropack_override/` beats the same file in any ordinary folder, whatever order the folders are
read in, and the log says `PREFERRED` on that line. This is for keeping a big pack whole and
stacking your own edits on top of it, the same idea as a loose folder overriding an installed pack
on RAGE MP. It works on a collection folder as well, so `mp_m_freemode_01_override/uppr_013_r.ydd`
still loads as part of `mp_m_freemode_01`. Two `_override` folders holding the same file are back
to first one found. Which copy wins is decided when the game starts, so restart FiveM after adding
an `_override` pack.

To switch a pack off without deleting it, put `disabled` at the front of its folder name:
`disabledPack1` is skipped whole, `Pack2` next to it still loads. Rename it back to turn it on
again. Files already showing in game stay until you restart, so restart FiveM after renaming.

| What | Where it goes | File types |
|------|---------------|------------|
| Clothes | a subfolder, such as `mp_m_freemode_01/` | `.ydd` `.ytd` |
| Animals | a subfolder, such as `a_c_husky/` | `.ydd` `.ytd` `.ymt` |
| Tattoos | straight in | `.ytd` |
| Where a tattoo sits, and how big it is | straight in | `.xml` |
| Animations | straight in | `.ycd` |
| Firearms | straight in | `.ydr` `.ytd` |
| Props | straight in | `.ydr` `.yft` `.ytd` |
| Vehicles | straight in | `.yft` `.ydr` `.ytd` |
| Sky and graphics textures | straight in, with the game's own name, such as `skydome.ytd` | `.ytd` |
| Graphics settings files | straight in, with the game's own name, such as `visualsettings.dat` | `.dat` |

### What this plugin cannot do: body skin and face overlays

These do not work through `tex_overrides`, and putting them there does nothing useful:

- `mp_fm_skin_*` (body skin, both genders, every tone)
- `mp_fm_faov_*` and `ng_hip_faov_*` (beards, eyebrows, lips, moles, freckles)
- `mp_eye_colour.ytd`

The plugin claims their names, wins the slot, and the game loads your file from it. The log says
so and it is telling the truth. The ped still draws the stock texture, because the ped builds its
face and body out of these before anything a streaming slot claim can reach. Confirmed in game on
b3751, 2026-09-08, after the slot claim was proved correct.

Put these in a FiveM mods folder package instead. Head models and head textures
(`head_000_r.ydd`, `head_diff_000_a_whi.ytd`) are components inside a collection folder and do
work through `tex_overrides` normally.

**[Step by step for each of these, with examples](docs/replacing-files.md)**

## Changing files while the game runs

You do not have to restart FiveM after every change. The plugin watches the `tex_overrides`
folder while you play and reacts on its own when something in it changes.

- Save an edited `overlays.xml` and the tattoo moves on your ped within a second or two. This
  makes tuning easy: nudge a number, save, look, repeat.
- Overwrite a `.ytd` or `.ydd` the plugin already uses and the file is read again straight away.
  You will not SEE the change until you restart, and that is the game, not the plugin. Once the
  game has loaded a file it holds on to it, and nothing reaches in and swaps it: taking the item
  off and putting it back on does not force a fresh read. Editing a file the game has not loaded
  yet is the case that shows up without a restart.
- Drop in a file with a name nothing else uses and it is picked up right away.

The one thing that cannot happen live is taking over a name the server or a DLC has already
loaded. Once the game holds a name it will not hand it over until it restarts, so the log says so
and asks you to restart. On the next launch the plugin claims the name early, before the server
mounts, and from then on editing that file applies live like everything else.

There is also a safety net. If the game crashes right after a live change, the plugin remembers
which files were involved. On the next launch it refuses to load them, and the log tells you.
That way one broken file cannot crash the game again and again. When you have fixed or replaced
the file, delete `_quarantine.txt` from `tex_overrides` and it loads normally again.

## Keeping FiveM's corner text out of screenshots

FiveM writes its version in one corner of the screen and "N mod packs loaded" in the other, and
both show up in every screenshot. To keep them out, open `_settings.txt` and list the keys you
take screenshots with:

```
hide_overlay = printscreen, f9
```

Press one of those keys and the two lines come off the screen for about a second while the
picture is taken, then come back. Nothing else on screen changes. The server's chat and HUD stay
exactly where they are. You can list `printscreen`, any of `f1` to `f12`, a letter, or a digit,
separated by commas. If you had a `_settings.txt` before this version, add the line yourself; the
plugin never rewrites that file.

One limit: the text comes off on the next frame, so the screenshot tool has to grab the screen a
moment after the keypress. ShareX, Steam, Medal and the like all do, and come out clean. Windows'
own PrintScreen (copy to clipboard) grabs the screen in the same instant as the key and may still
show the text.

To keep the text off the whole time you play, use `hide_overlay = always` instead of a key
list. Either way it is only your own screen: the server and other players see nothing different.

## Update check

At startup the plugin asks GitHub one question: what is the newest release number? If a newer
version is out, a small popup tells you and asks if you want it downloaded and installed for you.
Yes downloads the new `.asi` from the release, checks that its SHA-256 matches the one
GitHub published for it, and puts it in place. It takes effect on your next FiveM restart. No
opens the releases page in your browser instead, and Cancel skips it. If a download does not match
the hash, nothing is installed and the log says so.

The version you had stays beside the new one as `texoverride.asi.old`. If the new version gives
you trouble, delete `texoverride.asi` and rename the `.old` file back to `texoverride.asi`.

To make updates install automatically without asking, set `auto_update = yes` in
`_settings.txt`. You still get a message saying what was installed, so an update never lands
without you knowing. The check itself cannot be turned off. See Settings below.

That is the plugin's only network use. It sends nothing about you, your game or your files, and if you are
offline it quietly does nothing.

One honest limit: when FiveM moves to a new game build, old plugin versions stop loading at all
(see [The build stamp](docs/build.md#the-build-stamp)). A plugin that does not load cannot show a popup, so
after a big game update, check the releases page yourself.

## Turning it off

Set `off = yes` in `_settings.txt` and restart FiveM. The plugin stays installed but returns
before it creates logs, events, hooks or worker threads. It does not rotate `texoverride.log` or
run the update check. That makes it a clean A/B control: the ASI still passes FiveM's loader
check, but none of texoverride's runtime machinery starts.

## Settings

The first time it runs, the plugin writes `_settings.txt` into your `tex_overrides` folder. Open
it in Notepad. Every option is listed and explained where it sits. Change a word, save, restart
FiveM.

```
# Install new versions on their own, without asking you first.
# The plugin always checks for a new version when it starts and always tells
# you when one is out. This only decides whether it asks before installing.
auto_update = no
```

That is the whole thing. `no` becomes `yes` and the option is on. Lines starting with `#` are
notes and the plugin skips them.

| Option | What it does |
|--------|--------------|
| `off` | Plugin stays installed but does nothing at all |
| `texture_budget` | `auto`, `game`, or a number of GB |
| `auto_update` | Installs new versions without asking |
| `hide_overlay` | Keys that take FiveM's corner text off the screen for a moment (`printscreen`, `f1` to `f12`, a letter, a digit), or `always` |
| `xray` | Key that opens a panel with your files, whose copy the game is showing and what fills texture memory. `f11` unless you change it, `no` for none |
| `stutter_log` | On unless you say `no`. Writes stutters and the frame rate of every minute into the log |
| `cleanup` | Off unless you turn it on. `yes` lets go of textures nothing uses once texture memory is 85% full. `max` also does map models and cars |

`yes`, `on`, `true` and `1` all mean on, `no`, `off`, `false` and `0` all mean off. Capital letters
do not matter.

If your `_settings.txt` is from an older version, the newer options are not in it, and they work as
the table says. To turn one off, add a line yourself:

```
xray = no
stutter_log = no
```

The log always carries full `DEBUG` detail, so there is nothing to switch on before you send it
to someone. Three older options are gone and the plugin removes their lines from your file on
the next start: `debug` (always on now), `no_update_check` (the check always runs) and
`force_reload` (it made the game crash, see the 0.8.26 changelog).

The file is only ever created, never rewritten, so your changes and any notes you add to it
survive every update. Delete it and you get a fresh one with the normal values.

If you used the older marker files (`_off`, `_debug`, `_budget.txt` and so on), you do not have
to do anything. The first time the plugin runs it copies each one into `_settings.txt`, deletes
it, and writes a line in the log saying what it moved. After that the settings file is the only
one there.

Two other files turn up in that folder on their own. The plugin writes those. Leave them alone,
apart from deleting `_quarantine.txt` when you want a quarantined file tried again.

| File | What it is |
|------|-----------|
| `_quarantine.txt` | Files refused after a crash; delete it to try them again |
| `_inflight.txt` | Scratch file used while registering; disappears on a clean exit |

## Textures gone, everything stuck on low detail

Walls go black, clothes stay blurry, and restarting fixes it for a while. That is the game running
out of texture memory. It is not your graphics card being too small: FiveM hands every machine the
same ceiling, so a 24 GB card and an 8 GB card get exactly the same one.

The plugin raises that ceiling for you by default, based on how much memory Windows reports your
card actually has free. You do not have to do anything. To pick the number yourself, or to leave
the game's own setting alone, use `texture_budget` in `_settings.txt`.

**[Why this happens, and what the numbers mean](docs/textures-and-budget.md)**

## Reading the log

Everything the plugin does is written to `plugins/texoverride.log`. It starts fresh on every
launch, and the previous session is kept beside it as `texoverride.log.old`, so a log survives a
crash. It never contains your Windows user name and is safe to paste publicly.

The [log checker](https://blancodagoat.github.io/texoverride/docs/check-log.html) reads it for you. Give it
the file and it lists what went wrong, which files are affected and how to fix it. It runs in your
browser and uploads nothing.

**[What every line in it means](docs/reading-the-log.md)**

## Why your antivirus may call it a trojan

It happens, and the honest answer is that the plugin does the things antivirus software watches
for. Not by accident and not hidden: it is what a game mod that changes what the game draws has to
do. It writes five bytes into the running game to redirect one function, keeps the original in
memory that is both writable and executable, scans the game's memory for byte patterns, and is an
unsigned file that almost nobody has run yet.

Names like `Wacatac`, `Injector` or `Trojan:Win32/Wacatac.B!ml` mean a heuristic fired, not that
something was found. The `!ml` on the end literally means a machine learning guess.

Every release is built from the source in this repository with `build.bat`, and its release notes
end with the SHA-256 of the file. Check the one you have against it:

```
certutil -hashfile texoverride.asi SHA256
```

If someone hands you a `texoverride.asi` from anywhere else and the hash does not match, do not run
it. That is the check worth doing, because a tampered copy is the one real risk here. The build is
also reproducible: the same source and the same compiler version give the same bytes, so you can
build it yourself and compare.

**[The rest, including what to keep switched on in Windows Security](docs/antivirus.md)**

## Ban risk, stated plainly

The total write to game code is one inline hook of about five bytes on a cosmetic asset-routing
function, plus MinHook's trampoline page. Beyond that the plugin writes data, not code:

- the handle words of its own claimed slots in the streaming info table, the same words Cfx's loader
  writes when a server overrides a file
- the position floats of tattoo presets you edited
- the game's texture budget, unless `texture_budget = game`

It also reads a few things for the log. With `stutter_log` on, it measures how long each frame takes,
how busy the game's main and drawing threads are, and how busy your whole PC is. With `xray` or
`hide_overlay` set, it checks whether that key is down. None of it leaves your PC.

The plugin never reads or writes health, money, weapons, positions, entity pools, network events or
player state, so there is no gameplay advantage in it and nothing that changes what other players see.

The residual risk is real and worth stating: a generic code-integrity scan can flag the patch
regardless of intent, and Cfx's tolerance of game-module hooks is practice, not a written
guarantee. It has run full connected sessions without a ban. Keep it to servers that opt in
(`sv_pureLevel 0` is the owner's own setting) and do not spread builds around.

## How it works

FiveM's own client mod paths cannot deliver ped textures, so the plugin works one layer down. It
registers your files with the game's streaming layer, which is the same thing a server does with
its `stream/` folder, then re-asserts them once a second so nothing takes the slot back. It never
edits or re-encrypts the game's archives, sends nothing to the server, and other players see no
change.

**[The full explanation, and why FiveM allows this](docs/how-it-works.md)**

## Limitations

- Proof of concept. It works, and you should still keep an eye on the log.
- Needs a rebuild whenever FiveM bumps the game build (see [the build stamp](docs/build.md#the-build-stamp)). Major game updates
  can also shift the byte patterns.
- Exact matching means you need the right collection name. Servers that re-stream clothing under
  their own custom DLC collections may not use the base collection for a given menu item. Trust
  the log over the base name.
- A `.ymt` can be replaced only if the game does not already have one under that exact name. Every
  animal ships its own, so an animal mod's `.ymt` is refused: the call that would replace it takes
  the game down. The rest of that mod still loads, and only parts it ADDED on top of the original
  animal stay unpickable.
- A reclaim changes what loads next, not what is already on screen. If an item was visible at the
  moment its slot was taken back (a server re-streamed it mid-session), take it off and put it
  back on once.
- At least one placement `.xml` needs 3 presets or more, most of them unedited, or the safety check
  cannot verify it. Once one file has passed, shorter or fully edited ones work too.
- Client-side only. Other players and the server see no difference.
- Animal mods that need a different skeleton cannot work. Only `.ytd`, `.ydd`, `.yft` and `.ymt`
  can be handed to the game this way, and the skeleton is in none of them.

## Build

`build.bat`, with the free Visual Studio Build Tools 2022. Builds are reproducible: the same
commit and the same compiler version give the same file, byte for byte.

**[Requirements, the build stamp and CI](docs/build.md)**

## Credits

Written by blancodagoat.

chocomintw contributes features, not only fixes. Replacing weapon models started as their
pull request in 0.8.8, and so did the log levels that turned the log into something you can
read instead of a wall of text. They also split the plugin out of one long file into the
`src/` tree it has now, and wrote the updater that offers you a new version and installs it
for you. Their issue #20 is why six scattered marker files became one settings file in
0.8.13.

chunguscodes forked the plugin and sends fixes as small, separate pull requests. Four of them
shipped in 0.8.6: the plugin now stops when its hook fails to install instead of carrying on and
crashing on the first file it touches, it no longer leaks thread handles, copying a large folder
into `tex_overrides` while the game runs no longer stalls it or drops a change, and builds are
reproducible with the build server building twice and comparing before it publishes anything.

## Files

```
src/                    modular C++ source (hook, streaming, budget, tattoo placement, live reload, gate)
dllmain.cpp             plugin entry point (DllMain)
build.bat               MSVC build; `build.bat dev` makes a test build with extra log lines
texoverride.rc          FX_ASI_BUILD stamp
minhook/                vendored MinHook, thread freezing removed
COLLECTIONS.md          every valid collection folder name, characters and animals
tools/make-zip.ps1      packs the release zip, folder list read from COLLECTIONS.md
tools/test_check_log.js tests the log checker, and that it still knows the lines the plugin writes
tools/run_tests.bat     builds and runs every test in tools/, used as the gate in CI
tools/watch_fivem.py    daily check for FiveM and GTA updates that would stop the plugin loading
tools/build_site.py     builds the website from site/ and the documents in this repository
site/                   the website's front page, styles and fonts
docs/replacing-files.md       the guides index: one row per thing you can replace
docs/guides/                  one short step by step guide each: clothes, tattoos, weapons, props, vehicles, animals, animations, limits
docs/reading-the-log.md       what every line in texoverride.log means
docs/textures-and-budget.md   why textures go missing, and the memory ceiling
docs/how-it-works.md          the streaming layer, and why FiveM allows this
docs/antivirus.md             why scanners flag it, and how to check the file yourself
docs/build.md                 building it yourself, the build stamp, CI
docs/overlay_index.tsv        every vanilla tattoo and overlay: name, file, position, texture
docs/client-side-dlc-packs.md how to run a DLC pack client side on FiveM (not texoverride)
CHANGELOG.md            what changed in each version
```

MIT licensed. MinHook is copyright Tsuda Kageyu, BSD-2-Clause; the Hacker Disassembler Engine
inside it is copyright Vyacheslav Patkov.
