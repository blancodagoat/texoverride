# Weapons

Swap the model or the textures of a gun or a melee weapon. Works for the game's own weapons and
for weapons your server adds. Only you see the change.

## What you need

- The weapon mod. Usually a `.ydr` (the 3D model) and a `.ytd` (the textures). A texture-only
  mod has just the `.ytd`, and that works too.

## Steps

1. Check the file names start with `w_`. Every GTA weapon does, for example `w_pi_pistol`.
2. Put the files straight into `tex_overrides`, not into a folder.
3. Start FiveM.

```
tex_overrides/
  w_pi_pistol.ydr          <- the model
  w_pi_pistol.ytd          <- the textures
  w_pi_pistol_mag1.ydr     <- the magazine, if the mod has one
```

## Weapons your server added

Start FiveM once and search `plugins\texoverride.log` for `Server file:`. Every weapon file the
server streams is listed there with its exact name. Name your files the same and restart.

## How you know it worked

Search the log for your file name. `OVERRIDE-REG`, `OVERRIDE-TAKEOVER` or `REDIRECT` means the
plugin took the slot for your file.

## Not working?

- **A `SKIP` line saying files go straight into tex_overrides.** You put them in a folder. Move
  them up one level and restart.
- **The gun looks the same.** Compare the name with the one in the log, letter by letter.
- **The old gun comes back up close.** The `_hi.ydr` file is missing. The log says
  `HALF INSTALLED` for it.
- **You changed a file while playing.** Restart FiveM.
- **Gun sounds** cannot be changed here. See [What it can't do](cant-do.md).
