# Tattoos

Swap the picture of a tattoo, or move, resize and turn it on your body. Works for the game's own
tattoos and for your server's custom tattoo packs. Only you see the change.

> It cannot add a brand new tattoo. It can only change one that already exists.

## Swap the picture

### What you need

- Your tattoo art as a `.ytd` file.
- The exact name of the tattoo you want to replace.

### Steps

1. Find the name of the tattoo:
   - **A tattoo from the game:** open [Tattoos and overlays](../overlay_index.tsv) and search for
     it. The `txd` column is the name you need.
   - **A tattoo from your server:** start FiveM once, open `plugins\texoverride.log` in Notepad
     and search for `Server file:`. The server's tattoo `.ytd` files are in that list.
2. Name your `.ytd` exactly the same, for example `mp_gr_tat_027_m.ytd`.
3. Put it straight into `tex_overrides`, not into a folder.
4. Restart FiveM. For a server tattoo this is required: dropping it in while you are connected
   does not work, because the server already holds that name.

```
tex_overrides/
  mp_gr_tat_027_m.ytd
```

### How you know it worked

Search the log for your file name. `OVERRIDE-REG`, `OVERRIDE-TAKEOVER` or `REDIRECT` means
the plugin took the slot for your file.

## Move, resize or turn a tattoo

Where a tattoo sits and how big it is are not part of the picture. They are numbers in a game
file called `overlays.xml`. You copy that file, change the numbers, and the plugin applies them.

### What you need

- [OpenIV](https://openiv.com/), to copy the file out of the game.
- Any text editor, such as Notepad.

### Steps

1. Get the `overlays.xml` that holds your tattoo:
   - **A tattoo from the game:** look it up in [Tattoos and overlays](../overlay_index.tsv). The
     `source` column is the path to open in OpenIV. Save the `.xml` to your computer.
   - **A tattoo from your server:** you need the server pack's own `overlays.xml`. Ask whoever made
     the pack.
2. Open the `.xml` in your text editor and find your tattoo by name.
3. Change the numbers:
   - `uvPos` moves it
   - `scale` makes it bigger or smaller
   - `rotation` turns it
4. Change only the tattoos you want moved. Leave every other entry exactly as it was.
5. Put the `.xml` straight into `tex_overrides` and start FiveM.

**Why step 4 matters.** Before it changes anything, the plugin checks the entries you did not touch
against the game, to be sure it has the right file. If you change nearly everything, there is
nothing left to check and the file is skipped.

**Tuning is live.** While you play, save the `.xml` and the tattoo moves within a second or two.
You can nudge a number, save and look again without restarting.

### How you know it worked

- `Loaded placement file: ...`: your `.xml` was read.
- `... layout solved`: it matched the game, so changes can be applied.
- `PLACEMENT: ...`: a change was applied.

## Not working?

- **The tattoo looks the same.** Check the name letter by letter, including `_m` or `_f` at the
  end. Male and female versions are separate files.
- **A server tattoo will not change.** Make sure the file was there before you started FiveM.
- **The `.xml` is skipped.** It is the wrong file, too much of it was changed, or the game has
  updated since you copied it. The log line says which.
- **`shop_tattoo.meta`** is the shop's price list, not the tattoo's looks. The plugin ignores it,
  and you never need to change it.

Skin, face paint, beards and eye colour look like tattoos but are a different case. See
[What it can't do](cant-do.md).
