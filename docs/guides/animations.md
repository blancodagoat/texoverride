# Animations

Replace an emote or another animation your server streams. Only you see the change.

> **Check this first.** The plugin can only replace animations your **server** streams. It cannot
> replace one that came with GTA. Step 1 tells you which kind yours is.

## What you need

- A `.ycd` file. The game calls it a clip dictionary: one file holding one or more animations
  (clips).
- The dictionary name and the clip name of the animation you want to change. Many servers publish
  a list of their emotes with both.

## Steps

1. Start FiveM once, open `plugins\texoverride.log` and search for `Server file:`. Every
   dictionary the server streams is listed:

```
Server file:       gtawpl_1.ycd              [overridable...]
Server file:       agangsign2@animation.ycd  [overridable...]
```

   If your dictionary is in the list, carry on. If it is not, it came with GTA and cannot be
   replaced.
2. Name your `.ycd` exactly like the dictionary, for example `gtawpl_1.ycd`.
3. Make sure it still holds **every** clip the original had. See below.
4. Put it straight into `tex_overrides`, not into a folder.
5. Restart FiveM.

## Keep every clip

Replacing a dictionary replaces all of it. If the original held three clips and yours holds one,
the other two stop working. Start from a copy of the original dictionary, swap the one clip you
want changed and keep the rest.

## How you know it worked

Search the log for your file name. `REDIRECT` means the server's file was swapped for yours.

## Not working?

- **Your dictionary is not in the `Server file:` list.** It came with GTA. This plugin cannot
  replace it.
- **The emote does nothing now.** Your file is missing the clip that is being asked for. Clip
  names inside the file are matched by number, so a clip can look right in a tool and still be
  the wrong one.
