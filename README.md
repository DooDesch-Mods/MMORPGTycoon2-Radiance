# MT2 Radiance

New lighting for MMORPG Tycoon 2: sunlight bounces, shadows are soft and water reflects the world.

> 🛟 **Need help or found a bug?** Get support at [support.doodesch.de/radiance](https://support.doodesch.de/radiance).

![The same places without and with Radiance](docs/before-after.png)

Left: the game. Right: with Radiance.

[Download on Nexus Mods](https://www.nexusmods.com/mmorpgtycoon2/mods/36) - [GitHub releases](https://github.com/DooDesch-Mods/MMORPGTycoon2-Radiance/releases)

## What it does

- Sunlight bounces off the ground, buildings and other surfaces and tints what is next to them. This includes light from places outside the picture.
- Glowing surfaces light their surroundings.
- Shadows are sharp where an object touches the ground and get softer with the distance to it.
- Water reflects the shore, buildings and the sky.
- Corners and gaps get soft shade.
- Cloud shadows move across the land, and sun rays show in the haze.

Everything is computed while you play, so new buildings are lit at once.

## Install

Requires Windows x64, MMORPG Tycoon 2 build 26719430 on Steam and [MT2 Mod Framework](https://www.nexusmods.com/mmorpgtycoon2/mods/25) 0.8.0 or newer.

1. Install MT2 Mod Framework.
2. Install the Radiance ZIP with the [Vortex extension](https://www.nexusmods.com/site/mods/2465), or put the folder `doodesch.radiance` into `mods` in your Framework profile.
3. Start the game and load a world.

## Settings

Change them in the in-game Mods window. They apply at once.

| Setting | Default | Meaning |
| --- | --- | --- |
| New lighting | on | Off shows the picture of the game |
| Quality | High | Fast uses only what the camera sees. High and Ultra add light from everything around it |
| Bounced light | 1 | Strength of the light from other surfaces |
| Water reflections | on | |
| Soft shadows | on | |
| Sun rays | 1 | Strength |
| Cloud shadows | on | |
| Glow of bright places | 1 | Strength |
| Rich colors | 1 | Strength of contrast and color |

## Limits

- Small objects outside the picture count only as coarse blocks in the bounced light.
- Sharp reflections show only what is in the picture. The rest is reflected as soft color.

## Not tested in the game yet

- Co-op.
- Dungeons, the title screen and the Antialias option of the game.
- Night and a moving sun.
- Radiance together with MT2 Performance or MT2 Environment.
- The latest shape of the cloud shadows, and the dark undersides of objects reflected in the water.

## Co-op

The mod changes only your own picture. Other players do not need it.

## Saves

The mod writes nothing into your saves. You can remove it at any time.

## Build

```powershell
cmake -S . -B build -A x64 -DMT2FW_SOURCE=<MT2 Mod Framework source>
cmake --build build --config Release
```

## License

See [LICENSE.md](LICENSE.md) and [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). Unofficial mod, not affiliated with VectorStorm.
