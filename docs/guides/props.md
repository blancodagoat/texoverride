# Props

A prop is any object that is not a character or a car: a phone, a radio, a notepad, a cardboard
box, a police laptop, a door. Works for the game's own props and for props your server adds.

## What you need

- The prop mod. Models are `.ydr` (a plain model) or `.yft` (a model with physics, like a door
  that swings). Textures are `.ytd`.

## Steps

1. Put the files straight into `tex_overrides`, not into a folder.
2. Keep the file names exactly as the mod ships them. The name is what picks the object.
3. Start FiveM.

```
tex_overrides/
  prop_cs_hand_radio.ydr   <- the model
  prop_cs_hand_radio.ytd   <- the textures
  prop_flag_sheriff.yft    <- a model with physics
```

## Props your server added

Start FiveM once and search `plugins\texoverride.log` for `Server file:`. Every prop file the
server streams is listed with its exact name. Name your files the same and restart.

## How you know it worked

Search the log for your file name. `OVERRIDE-REG`, `OVERRIDE-TAKEOVER` or `REDIRECT` means the
plugin took the slot for your file.

## Not working?

- **A `SKIP` line saying files go straight into tex_overrides.** You copied the pack in as a
  folder. Move the files up one level and restart.
- **The object looks the same.** Check the name. `prop_beer_bottle` and `prop_beer_bottle_01`
  are different objects.
- **You changed a file while playing.** Restart FiveM.
