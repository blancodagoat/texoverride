# Animals

Replace how a dog, cat or other animal looks. Only you see the change.

## Two kinds of animal

Eight animals are built from a folder of parts, like your own character:

```
a_c_chop  a_c_husky  a_c_mtlion  a_c_panther
a_c_retriever  a_c_rottweiler  a_c_sharktiger  a_c_shepherd
```

Every other animal (pug, poodle, westy, cat, coyote, deer, cow, pig, rabbit, rat, birds and fish) is
one single model with no folder.

## Steps for the eight folder animals

1. Put the animal's folder straight into `tex_overrides`. Most mods are already laid out right.
2. Any loose file, such as `a_c_shepherd.yft`, goes at the top of `tex_overrides`, not in the
   folder.
3. Start FiveM.

```
tex_overrides/
  a_c_shepherd/
    head_000_r.ydd
    head_diff_000_a_whi.ytd
  a_c_shepherd.yft
```

## Steps for every other animal

1. Put the files straight into `tex_overrides`, no folder: `a_c_pug.ydd`, `a_c_pug.ytd`,
   `a_c_pug.yft`, `a_c_pug.ymt`.
2. Start FiveM.

## Server pets

Servers add their own pets, such as `canine`, `caninepd` or `blackcat`. Those are folder
animals. Start FiveM once, search `plugins\texoverride.log` for `Server collection:` to get the
exact name, make a folder with that name and put the parts in it.

## How you know it worked

Search the log for your file name. `OVERRIDE-REG` or `OVERRIDE-TAKEOVER` means the plugin took the
slot for your file.

## Not working?

- **The log says the `.ymt` was ignored.** For the eight folder animals that is on purpose. The
  game already owns that name and replacing it crashes the game. The rest of the mod still loads.
  You only lose extra parts the mod added on top of the original animal.
- **The animal is stretched or broken.** The mod uses a different skeleton than the original
  animal. That cannot work, because the skeleton is in a part of the game the plugin cannot reach.
- **You changed a file while playing.** Restart FiveM.
