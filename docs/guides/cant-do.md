# What it can't do

The plugin replaces files the game already has, on your screen only. This page lists what falls
outside that, and what to use instead.

## Skin, face overlays and eye colour

These files load, the log looks fine, and your character still looks stock. The game builds the
body from them before the plugin can reach them.

- `mp_fm_skin_*` (body skin)
- `mp_fm_faov_*` and `ng_hip_faov_*` (beards, eyebrows, lips, moles)
- `mp_eye_colour.ytd`
- `mp_f_freemode_01^uppr_*.ydd` style names with a `^` in them

**Instead:** put them in a FiveM `mods` folder package. Head models (`head_*_r.ydd`) and head
textures (`head_diff_*.ytd`) in a collection folder do work, see [Clothes](clothes.md).

## Adding new things

It can only replace something that already exists. It cannot add:

- a new vehicle with its own name
- a new tattoo
- new handling, colours or other `.meta` data

**Instead:** use the mod as the `mods` folder package it came as.

## Most `.dat` files

Only `.dat` files that change how the game looks are loaded: `visualsettings.dat`, `hudcolor.dat`,
`distantlights.dat`, `distantlights_hd.dat`, `vfx.dat`, `decals.dat`, `decals_cs.dat`, `ptxclipregions.dat`, and
the effect files `bloodfx`, `entityfx`, `explosionfx`, `firefx`, `liquidfx`, `materialfx`, `scriptfx`,
`weaponfx` and `wheelfx`. Any other `.dat` gets a `SKIP` line in the log.

These files, and sky and graphics textures such as `skydome.ytd`, are read once while the game starts. Restart
FiveM after you add, change or remove one.

## Sounds

Gun sounds and other audio (`.awc` files) are not loaded the way models and textures are, so the
plugin has nothing to replace.

**Instead:** a `mods` folder package.

## Animations that came with GTA

Only animations your server streams can be replaced. See [Animations](animations.md) for how to
tell.

## Story characters and maps

Story characters (Franklin, Michael, Trevor and the cutscene cast) and map files are refused on
purpose, so a file can never land on the wrong thing.

## Changing a file while you play

Once the game has drawn an item it keeps it. Changing that file needs a restart of FiveM. The one
exception is a tattoo's position, which updates live. See [Tattoos](tattoos.md).

## Other players' screens

Other players and the server see no difference. The plugin only changes what your own game draws.

## Servers with pure mode on

The plugin only loads on servers that allow plugins (`sv_pureLevel 0`). See
[the Guide](../../README.md) for what to do if it stops loading.
