# Changelog

## 0.1.7

### Changed

- The Mods window of MT2 Mod Framework 0.10.0 and newer shows a game icon for Radiance.

## 0.1.6

### Fixed

- Since 0.1.5, characters could lose part of their shadows when the sun stood low.

## 0.1.5

### Fixed

- Shadows of characters and other small things flickered and broke up into dots. They are whole now.
- In low sun, single dark dots no longer appear on lit ground.
- The edges of shadows no longer show steps when you zoom out.

## 0.1.4

### Fixed

- In regions with warm light, bright houses cast a strong orange glow on the ground around them. Bounced light now keeps the hue of the surface it comes from.

## 0.1.3

### Fixed

- Water far from the camera showed a fine pattern of dots, and steep waves of MT2 Waves showed flat blue spots. The water mirrored itself there. It now mirrors only what stands above it.

### Checked in the game

- Together with MT2 Waves in a large world with several towns and a long coast.

## 0.1.2

### Fixed

- After some starts, a bright rim showed around buildings. It appears when the game uses its own building shader instead of the changed one. Radiance now adds its changes in that case.

### Checked in the game

- Together with MT2 Environment. The game used its own building shader in that start, and no rim showed.

## 0.1.1

### Known issue

- After some starts, a bright rim shows around buildings and plants. Restarting the game usually removes it. Version 0.1.0 has the same issue.

### Changed

- Of the things outside the picture, only materials that always glow light their surroundings.

### Checked in the game

- The rounder cloud shadows and the darker undersides of objects in the water.
- The Antialias option of the game.
- Radiance together with MT2 Performance.
- Night and a moving sun with MT2 Environment. Apart from the bright rim, both ran together without errors.

## 0.1.0

### Added

- Sunlight bounces between surfaces and tints them, also from places outside the picture.
- Glowing surfaces light their surroundings.
- Shadows get softer with the distance to the object.
- Water reflects the shore, buildings and the sky.
- Soft shade in corners, moving cloud shadows and sun rays in the haze.
- Quality levels Fast, High and Ultra.
- With the Environment mod, reflections use its sky, and its cloud shadows replace those of Radiance.
