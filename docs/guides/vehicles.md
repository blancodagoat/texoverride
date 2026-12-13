# Vehicles

Replace the look of a car, bike, boat or aircraft the game already has. Only you see the change.

> A mod that **adds** a new vehicle with its own name does not work here. Keep using it as a
> `mods` folder package. See [What it can't do](cant-do.md).

## What you need

- The vehicle mod's model and texture files, all named after the vehicle:

```
bagger.yft        <- the model
bagger_hi.yft     <- the close-up model
bagger.ytd        <- the paint and parts
bagger+hi.ytd     <- close-up textures (not every mod has one)
```

## Steps

1. If the mod came as a `.rpf` package, open it in [OpenIV](https://openiv.com/) and walk down to
   `dlc.rpf`, then `x64`, then `vehicles.rpf`.
2. Drag the `.yft` and `.ytd` files out.
3. Put them straight into `tex_overrides`, not into a folder.
4. Leave the `data` folder (`handling.meta`, `carcols.meta` and the rest). The plugin cannot use
   it.
5. Start FiveM.

## How you know it worked

Search `plugins\texoverride.log` for the vehicle name. `OVERRIDE-REG`, `OVERRIDE-TAKEOVER` or
`REDIRECT` means the plugin took the slot for your file.

## Not working?

- **It drives differently or the colours are wrong.** That lives in the `.meta` files, which the
  plugin cannot change. Only the model and textures are replaced.
- **Nothing changed.** Check the file name matches the vehicle you spawn. Servers often stream
  their own cars under their own names. Search the log for `Server file:` to see them.
- **You changed a file while playing.** Restart FiveM.
