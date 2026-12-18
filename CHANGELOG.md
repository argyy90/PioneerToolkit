# Pioneer Toolkit – Changelog

One entry per version. Status: **in preparation** → **live (date)**.
When a version goes live, mark it live and start a new entry for the next version right away.
Changes are grouped, in this order (leave out empty groups): New features, Improvements, Performance,
Crash prevention, Bug fixes, Localization. The block of a version can be copied 1:1 into the ficsit.app changelog.

---

## 1.1.7 – in preparation

**New features**

- Alternate recipes window (Research browser): all locked alternate recipes sorted by category, one click unlocks, learned ones can be unresearched there
- Faster build menu (on by default, Settings → Performance): opens faster (hidden Blueprints and Customizer tabs are set up only when shown, steps the game did twice are done once), no stutter while typing in the search (result tiles are reused), Enter only leaves the search bar, the first click after a search counts. Idea and inspiration: the Snappy Build Menu mod by slyfox, thank you! With Snappy installed, Snappy does this instead
- Christmas look for the menu from 1 December to 15 January: falling snowflakes, a light chain, a tree and a snowman; the small tree next to the language flag switches it off
- Error report: when the toolkit runs into an error, or crashed last time, a window shows a report to copy and paste into a GitHub issue (nothing is sent automatically)
- Iris, a chibi companion (Iris button at the top of the menu, off by default): tips, joy over milestones, research and Space Elevator phases, walks, a fright when the power goes out
- Play as Iris (Iris panel): small or grown-up Iris as your character (third person and your arms, only on your PC)
- Hide equipment on your character (Iris panel): gas mask, jetpack / hoverpack and Blade Runners, only the look

**Bug fixes**

- Node upgrade: going back up to a node's own purity after a downgrade is always free and possible (the Upgrade button could stay greyed out); prices are loaded when the window opens if they were not loaded yet

## 1.1.6 – live (2026-12-17)

**New features**

- Playtime popup: click the time bar for the save's playtime (real time), last save, next autosave, Space Elevator phase, milestones and buildings; closes after 5 seconds
- Steam playtime in the popup, next to the save playtime (Steam version only)
- Depot upload (Factory → Production): the dimensional depot uploads at belt speed, Mk.1 (60 / min) to Mk.6 (1200 / min), for uploaders and the inventory upload (host / single player)
- Toolkit notifications (Display → On screen): the game's messages, unlock banners and the autosave countdown as movable toasts in the toolkit's look (off by default)
- Creatures (World page): creature hostility and Arachnophobia mode, the game's own options right in the menu
- Screenshots (Display page): "Hide HUD for screenshots" (optional key) and a button for the game's photo mode
- Easter egg: the surprise behind the logo has grown, and finding it may change more than just the menu

**Improvements**

- Smoother menu: soft page fade when switching tabs, sidebar icons light up on hover
- Cleaner menu look: the same colors, spacing and text sizes everywhere, one frame for all side panels
- Vehicles: one row each for "Full speed in curves" and "uphill", a Types button picks vehicles and / or trains
- Resource nodes: one "All nodes" switch, the Purity button picks impure, normal or pure
- Side panels: explanations below the list instead of tiny text under each name; game icons in the Unlimited length panel
- MAM: "Unlock research tree" button in locked research trees
- Search fields (items, research): X clears the search
- Settings: Info box removed
- Help popups ("i") for Items, Saved locations and the Menu card

**Bug fixes**

- Game speed no longer inflates the saved playtime (at 2x, 5 minutes were saved as 10)
- Saved menu colors show up again after loading a save
- Enter skips ADA's messages again while the toolkit chat is on
- Help popups keep their dark background when the cards are see-through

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
