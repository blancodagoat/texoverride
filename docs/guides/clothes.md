# Clothes

Swap a top, trousers, shoes, hair, a mask, a hat or any other piece of clothing on your own
character. Only you see the change.

## What you need

- The clothing mod. Inside it you want the `.ydd` files (the shape of the item) and the `.ytd`
  files (the picture painted on it). Some mods only have one of the two. That is fine.

## Steps

1. Open the `tex_overrides` folder (it sits next to `texoverride.asi` in `FiveM.app\plugins`).
2. Open the folder for your character:
   - `mp_m_freemode_01` for a male character
   - `mp_f_freemode_01` for a female character
   - hats, glasses, watches and other worn props go in the same name with `_p` added:
     `mp_m_freemode_01_p`, `mp_f_freemode_01_p`
3. If the mod's readme names a longer folder, such as `mp_m_freemode_01_mp_m_gunrunning_01`, open
   that one instead. The download already has a folder for every name, so you never make one.
4. Copy the mod's files into the folder. Do not rename them.
5. Start FiveM.

```
tex_overrides/
  mp_m_freemode_01/
    jbib_012_u.ydd              <- the shape of the item
    jbib_diff_012_a_uni.ytd     <- the picture painted on it
```

## Which item it changes

The file name decides it, nothing else. `jbib_012_u.ydd` replaces whatever `jbib_012_u` already
was. You never pick a slot or type a number. The first part of the name is the body part:

| Name starts with | What it is |
|---|---|
| `head` | face shape |
| `berd` | masks |
| `hair` | hair |
| `uppr` | arms and upper body |
| `lowr` | legs and trousers |
| `hand` | bags and parachutes |
| `feet` | shoes |
| `teef` | chains, ties and other accessories |
| `accs` | undershirts |
| `task` | body armour and vests |
| `decl` | decals and badges |
| `jbib` | tops and jackets |
| `p_head`, `p_eyes`, `p_ears`, `p_lwrist`, `p_rwrist` | hats, glasses, earrings, watches, bracelets |

## Clothes your server added

Many servers add their own clothing under their own folder names. Those work too, you just need
the right name.

1. Start FiveM once and join your server.
2. Open `plugins\texoverride.log` in Notepad.
3. Search for `Server collection:`. Every folder name the server uses is listed, with a note
   saying whether the plugin can reach it.
4. Put your files in a folder with that exact name inside `tex_overrides`, then restart FiveM.

Server pets and server characters work the same way, for example `canine` or `blackcat`.

## Keeping packs apart

You can wrap packs in your own folders. Only the folder the file sits in directly has to be the
right name:

```
tex_overrides/
  my_winter_pack/
    mp_f_freemode_01/
      jbib_013_u.ydd
```

If two packs have the same file, the first one found wins and the log says `DUPLICATE` for the
other. To choose the winner yourself, end its outer folder name with `_override`, like
`my_winter_pack_override`.

## How you know it worked

Open `plugins\texoverride.log` and search for your file name. You want one of these:

- `OVERRIDE-REG` or `OVERRIDE-TAKEOVER`: the plugin took the slot for your file.
- `LOADED: ... from your file`: the game drew your version.

## Not working?

- **The item looks the same.** It probably comes from a different folder than the one you used.
  Check the `Server collection:` lines, as above.
- **A `SKIP` line with your file on it.** The reason is written on the same line. Usually the file
  is not named like a body part, or it is in the wrong kind of folder.
- **A `HALF INSTALLED` line with your file on it.** The model has no texture. Copy the mod's `.ytd`
  files in next to the `.ydd`.
- **You changed a file while playing.** Restart FiveM. Once the game has drawn an item it keeps
  it until the next start.
- **`LOADED: ... from the GAME file`.** The game read its own copy before the plugin got there.
  Restart FiveM.

Every folder name that came with the game is listed in [Collection names](../../COLLECTIONS.md).
