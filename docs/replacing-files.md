# Guides

Pick what you want to change. Each guide has the same parts: what you need, the steps, how to see
it worked in the log, and what to check when it did not.

| Guide | Where the files go | File types |
|---|---|---|
| [Clothes](guides/clothes.md) | a folder named after your character | `.ydd` `.ytd` |
| [Tattoos](guides/tattoos.md) | straight in | `.ytd` `.xml` |
| [Weapons](guides/weapons.md) | straight in | `.ydr` `.ytd` |
| [Props](guides/props.md) | straight in | `.ydr` `.yft` `.ytd` |
| [Vehicles](guides/vehicles.md) | straight in | `.yft` `.ytd` |
| [Animals](guides/animals.md) | a folder, or straight in | `.ydd` `.ytd` `.yft` `.ymt` |
| [Animations](guides/animations.md) | straight in | `.ycd` |
| [What it can't do](guides/cant-do.md) | | |

"Straight in" means into `tex_overrides` itself, next to the folders, not inside one.

**One rule for all of them:** the file name decides what gets replaced. Keep names exactly as the
mod ships them, or exactly as the log lists them for files your server adds.

Not sure where to start? Install the plugin, join your server once, then open
`plugins\texoverride.log`. [Reading the log](reading-the-log.md) explains every line.
