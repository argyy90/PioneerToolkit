<img src="Logo.png" width="128" alt="Pioneer Toolkit logo">

# Pioneer Toolkit

All-in-one cheat and utility menu for **Satisfactory** (single player only).
Open the menu in game with **Insert** (or type `!menu` in the chat).
Built with the Satisfactory Mod Loader (SML 3.12, Unreal Engine 5.6 CSS).

## Features (overview)

- **Movement:** fly (double-tap Space), no clip, fly speed presets (editable), on-screen fly bar, hoverpack range 500 m
- **Player:** invincible, heal me, no fall damage, no radiation, no ammo, one hit kill, health bars for creatures
- **Factory:** no cost / no power / no fuel, unlimited belt / pipe / lift / wire / vehicle path length, stubby lifts,
  fill and trash buttons in machine windows, all nodes pure, node upgrade, mass upgrade tool
- **Vehicles:** full speed in curves and uphill for self-driving vehicles and trains
- **Research:** no research time, unlock / unresearch from a browser
- **Items:** give items, favorites bar (sortable)
- **World / Display:** teleports (sortable), game speed, time of day, weather, no fog, resources and collectibles on the map,
  time bar, FPS, stopwatch, performance graph with log
- **Chat:** own chat window with history and commands (`!menu`, `!fly`, `!tp`, `!speed`, ...)
- **Keys:** all main actions can be bound in Settings
- **Languages:** 13 languages, follows the game language automatically or pick one with the flag next to X

## Screenshots

<img src="docs/screenshots/factory.png" width="420" alt="Factory">
<img src="docs/screenshots/movement.png" width="420" alt="Movement and player">
<img src="docs/screenshots/teleports.png" width="420" alt="Teleports">
<img src="docs/screenshots/research.png" width="420" alt="Research">
<img src="docs/screenshots/items.png" width="420" alt="Items">
<img src="docs/screenshots/world.png" width="420" alt="World">
<img src="docs/screenshots/display.png" width="420" alt="Display and map">
<img src="docs/screenshots/resources.png" width="420" alt="Resources on the map">
<img src="docs/screenshots/onscreen.png" width="420" alt="On-screen bars">
<img src="docs/screenshots/chat.png" width="420" alt="Chat">
<img src="docs/screenshots/settings.png" width="420" alt="Keys and settings">

## Building

1. Set up the SML modding project (Unreal Engine 5.6 CSS) as described in the
   [SML documentation](https://docs.ficsit.app/).
2. Put this folder at `SatisfactoryModLoader/Mods/PioneerToolkit`.
3. Build with **Alpakit** ("Alpakit Dev PioneerToolkit").
   After changing `Config/AccessTransformers.ini` or `PioneerToolkit.Build.cs`, restart the editor before building.

## Made with AI assistance

The source code, the menu icons, the logo and the texts were created with generative AI (Claude by Anthropic),
directed, tested and reviewed by the author. Details: see the *AI Usage Transparency* section in `SMR_DESCRIPTION.md`.

## Credits

- Node upgrade prices are taken from the *NodeUpgrade* mod (MIT license, see `LICENSE-NodeUpgrade.txt`).
  The node upgrade code itself is written from scratch.
- The mass upgrade tool is inspired by the *MassUpgrade* mod; no code was copied.

## License

MIT, see `LICENSE`. The node upgrade prices taken from the NodeUpgrade mod are under its own MIT license (`LICENSE-NodeUpgrade.txt`).
