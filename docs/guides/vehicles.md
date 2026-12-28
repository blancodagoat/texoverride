# Vehicles

Replace the look of a car, bike, boat or aircraft. It can be one that came with GTA or one your
server added. Only you see the change.

> A mod that **adds** a new vehicle, one that neither GTA nor the server has, does not work here.
> Keep using it as a `mods` folder package. See [What it can't do](cant-do.md).

## Find the vehicle's name

The file name decides which vehicle is replaced, so you need its exact name first.

- **It came with GTA:** use the spawn name, such as `bagger` or `sultan`.
- **Your server added it:** join the server once, then close FiveM. Open
  `plugins\texoverride.log` and search for `Server file:`. Look for the vehicle's `.yft`. If the
  line says `policecar1.yft`, the name is `policecar1`.

## What you need

- The vehicle mod's model and texture files, all named after the vehicle you are replacing:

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
3. If they are named after a different vehicle, rename them. To put a `bagger` mod on
   `policecar1`, `bagger_hi.yft` becomes `policecar1_hi.yft`, and the same for the others. Keep the
   `_hi` and `+hi` parts.
4. Put them straight into `tex_overrides`, not into a folder.
5. Leave the `data` folder (`handling.meta`, `carcols.meta` and the rest). The plugin cannot use
   it.
6. Start FiveM.

## How you know it worked

Search `plugins\texoverride.log` for the vehicle name. `OVERRIDE-REG`, `OVERRIDE-TAKEOVER` or
`REDIRECT` means the plugin took the slot for your file.

## Not working?

- **It drives differently or the colours are wrong.** That lives in the `.meta` files, which the
  plugin cannot change. Only the model and textures are replaced.
- **Nothing changed.** Check the file name matches the vehicle you spawn. Servers often use their
  own names, see [Find the vehicle's name](#find-the-vehicles-name).
- **The old model comes back up close.** The `_hi.yft` file is missing. The log says
  `HALF INSTALLED` for it.
- **Wheels or tuning parts look off.** Those are set up for the original vehicle. A mod with a very
  different shape will not line up with them.
- **You changed a file while playing.** Restart FiveM.
