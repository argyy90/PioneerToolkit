# Pioneer Toolkit – Changelog

One entry per version. Status: **in preparation** → **live (date)**.
When a version goes live, mark it live and start a new entry for the next version right away.
Changes are grouped, in this order (leave out empty groups): New features, Improvements, Performance,
Crash prevention, Bug fixes, Localization. The block of a version can be copied 1:1 into the ficsit.app changelog.

---

## 1.1.6 – in preparation

**New features**

- Playtime popup: click the time bar (with the cursor shown, e.g. while the toolkit menu is open) and a small window in the same look slides in under it: total playtime of this save, time since loading, last save, next autosave, Space Elevator phase, unlocked milestones and number of buildings. Times are real time (Game speed does not make them run faster), its darkness follows the time bar background slider; click again to close, it also closes by itself after 5 seconds
- Steam playtime: the popup also shows your whole Satisfactory playtime on Steam, next to the save playtime (Steam version only)
- Easter egg: the surprise behind the logo has learned a few new tricks, and once found it may now and then drop by in the game too
- Depot upload (Factory page, Production): the dimensional depot uploads at the speed of a belt, from Mk.1 (60 / min) to Mk.6 (1200 / min), chosen with the Speed button and the belt icons. Works for uploaders in the world and for the upload from your inventory; off gives the game's own speed back. An uploader can not be faster than its belt (host / single player)
- Toolkit notifications (Display page, On screen): the game's messages at the top left (power out and the rest), the milestone / research unlock banner with what it unlocks, and the autosave countdown show up as toasts in the toolkit's look instead, with the game's icon. Move puts them anywhere on screen (drag, right click: default place); off by default, only changes your own screen
- Creatures (World page): creature hostility (Default, Passive, Retaliate) as a dropdown and Arachnophobia mode (Stingers become cats) right in the menu. These are the game's own options, so the toolkit and the game's options menu always show the same
- Screenshots (Display page): "Hide HUD for screenshots" hides the game's HUD and everything of the toolkit (optional key), and a button opens the game's photo mode

**Improvements**

- Photo mode: the toolkit's time bar, bars, FPS, stopwatch, chat and the rest hide on their own while the game's photo mode is on, and come back afterwards
- Smoother menu: the page fades and slides in softly when you switch tabs, sidebar icons light up and grow a little when the mouse is over them, and the selected tab blends in (short animations, nothing runs while the menu is still)
- Cleaner menu look: the same colors, spacing and text sizes everywhere, all side panels share one frame, and the close buttons (X) light up when the mouse is over them
- Vehicles card is shorter: "Full speed in curves" and "Full speed uphill" are one row each, the Types button next to them picks vehicles and / or trains (both by default; unchecking both turns the row off, turning it on again checks both)
- Resource nodes: one "All nodes" switch instead of three; the Purity button next to it picks impure, normal or pure, and the switch always shows the chosen one in its color (e.g. "All nodes: Pure" in green, like in the Node Upgrade window)
- Side panels with check boxes (unlimited length, time bar, vehicles): the tiny text under each name is gone, the explanations are listed readable below the list (and shown as tooltip)
- Unlimited length panel: belts, pipes, lifts, power wires, vehicle paths and railways show the game's icons, like the other lists
- MAM: a locked research tree shows an "Unlock research tree" button in the top left corner; it unlocks the tree as if you had found its item, after that the usual "Unlock research" buttons work there
- Search fields (items, research) have a small X on the left that clears the search with one click
- Settings: the Info box is gone (the version is shown at the top left of the menu, fly speeds are edited in the game)
- Help popups ("i") explain the new features too: toolkit notifications and their position, time bar values, the fill / trash list, search fields, the MAM unlock button; Items, Saved locations and the Menu card got their own help

**Bug fixes**

- Game speed no longer inflates the playtime the game saves (at 2x, 5 minutes were saved as 10); time played with Game speed before 1.1.6 stays as it was
- Saved menu colors show up again after loading a save (before, they only appeared after saving or removing a color)
- Enter skips ADA's messages again while the toolkit chat is on (before, it opened the toolkit chat instead)
- Help popups ("i") keep their dark background when the cards are see-through

**Localization**

- All new texts in all 13 menu languages

## 1.1.5 – live (2026-12-17)

**New features**

- Load new blueprints without reloading the save: Factory → Blueprints → "Load" picks up blueprint files you copied into the world's blueprint folder while playing (host / single player)
- "Load new blueprints" button in the game's build menu, next to the tabs, while the Blueprints tab is open (can be hidden: Factory → Blueprints → "Load button in the build menu")
- Blueprints from another world, only when you ask: in Factory → Blueprints pick a world and press "Take over". Blueprints this world lacks are copied from that world's blueprint folder and loaded (nothing is overwritten); if the toolkit remembered that world's categories (it does for every world you play, at start and when you open the pause menu), they are created here and the blueprints sorted into them

**Improvements**

- Easter egg: there is more to discover now (click the toolkit logo at the top left of the menu 5 times quickly)

## 1.1.4 – live (2026-12-16)

**New features**
- All nodes impure and All nodes normal, next to All nodes pure: only one can be on, turning it off restores the original purities (also after switching between them); Node Upgrade pauses while one is on
- Time bar: a Values button next to Show time bar opens a side panel to choose which times are shown (session, in-game, local); at least one always stays on
- Unlimited length now also covers railways: drag out up to 1 km at once, the track is split into normal pieces right after building so trains, pathfinding and power work as usual
- Unlimited length: a Types button opens a side panel to turn belts, pipes, lifts, power wires, vehicle paths and railways on or off one by one; at least one always stays on
- Fill / trash: a List button opens a side panel that shows which machine, container or vehicle is kept full or emptied, with which item; a dropdown shows only one machine type, X stops a single job, Stop all stops every job of the chosen type (updated only when a job starts or stops)
- Own menu colors: a + button next to the six menu colors opens a color picker side panel with hue, saturation and brightness bars (like the game's color picker) and a color code field (#RRGGBB) to paste a code; save up to 12 own colors, they also show in the Menu card
- Easter egg: click the toolkit logo at the top left of the menu 5 times quickly and see what happens

**Improvements**
- Unlimited length: shorter switch name and short, clear descriptions in its Types panel and info text
- Fly card: tidier layout, all switches first, then the fly speed with a normal-sized Edit button; the fly bar settings are now in their own Fly bar card (like the Teleport bar)

**Bug fixes**
- Vehicle paths longer than 100 m (Unlimited length): the hologram no longer turns red just because of its length; real problems (too sharp curves, no floor, obstacles) still show red
- Stubby lifts: the shortest lift built downward now shows its full hologram (before, the lower half was missing)

## 1.1.3 – live (2026-12-15)

**New features**
- Sort teleports by drag & drop; starred teleports stay on top in favorites bar order
- Favorites panel in the Items page – sort the favorites bar by drag & drop

**Improvements**
- New teleports get the next free default name

**Performance**
- Checks run when something changes instead of on timers
- Much faster menu build (item grid and research lists only build visible rows) and no per-frame checks for switches, tabs and buttons

**Crash prevention**
- The toolkit waits until the world has finished loading before it starts

**Bug fixes**
- Possible crash when Node Upgrade restored nodes on load
- No flicker when favorites or teleports change

**Localization**
- Fly speed names (slow, medium, fast, insane) in all menu languages

## 1.1.2 – live (2026-12-14)

**New features**
- Fly speed editor – set the speed of each preset (slow, medium, fast, insane) with sliders, up to 1000 m/s

**Crash prevention**
- Multiplayer: joining a game or running a dedicated server no longer risks a crash; world-changing features (items, unlocks, teleport, fly, mass and node upgrade) are host only

**Bug fixes**
- With the toolkit chat enabled, pressing Enter in a machine window could open the game's hidden chat in the background

## 1.1.1 – live (2026-12-14)

**Localization**
- 13 menu languages; follows the game language automatically, or pick one with the flag button next to X

## 1.1.0 – live (2026-12-14)

**New features**
- Hoverpack range 500 m
- With No cost the jetpack uses the fuel you pick, even without it in the inventory
- Performance graph with spike log

**Improvements**
- Adjustable width and height of the on-screen bars; they stay behind the pause menu
- Smooth color transitions in the line at the top of the menu

## 1.0.0 – live (2026-12-13)

- First release
