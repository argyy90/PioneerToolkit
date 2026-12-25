# Pioneer Toolkit – Changelog

One entry per version. Status: **in preparation** → **packed (date), not uploaded yet** (only while ficsit.app is not available) → **live (date)**.
When a version goes live, mark it live and start a new entry for the next version right away.
Changes are grouped, in this order (leave out empty groups): New features, Improvements, Performance,
Crash prevention, Bug fixes, Localization. The block of a version can be copied 1:1 into the ficsit.app changelog.

---

## 2.0.2 – in preparation

**New features**

- Menu layouts: choose between Default, Ring and Side bar (Settings > Menu layout). All have the same options
- Menu themes: Workshop, Blueprint, Uranium, Day shift and Blue rose, for every layout (Settings > Menu theme). Your menu color stays yours

**Bug fixes**

- Closing the activity log, the player list or the alternate recipes with the X could close the whole menu and leave the cursor on the screen
- Weather: "Game default" now changes the weather right away. Before, the chosen weather could stay for up to 30 minutes

---

## 2.0.1 – packed (2026-12-24), not uploaded yet

**New features**

- Session statistics: own window for this session or the whole save with playtime, production, buildings, sink points, deaths and distance. Can be switched off on the World page, then nothing is tracked
- Settings profiles: keep different sets of settings and switch between them. Language, keys and saved colors stay the same in every profile
- Quick page: mark switches with a star to collect them there. Optional quick bar on screen with 1 to 10 switches
- "N active" button at the top of the menu: shows all switched on options on one page
- Machine inspect (Display page): window with efficiency, power, input and output of the machine you look at. Off by default
- Hoverpack (Movement page): own values for speed, acceleration, friction and search radius (up to 1 km). Replaces "Hoverpack range 500 m", which stays on if you had it on
- Extractors on the world grid (Factory page): new miners, oil and well extractors and geothermal generators line up with foundations. Off by default
- Train stations keep running (Factory page): freight platforms keep taking in and giving out while a train is docked. Off by default
- Inventory: "Clear" button next to the trash can removes all items after a confirmation (equipment stays)
- Key bindings: combinations with Ctrl, Shift and Alt, mouse buttons and mouse wheel, a note when the game uses the same key, and "Clear all". Your current keys stay
- Fly speeds: own keys for each speed and next / previous. The key for fly on / off is now there too (Movement page, "Keys" next to Fly)
- Iris: four personalities (friendly, sarcastic, calm, chaotic), and she comments on and counts your deaths
- Multiplayer: "Players" list with state, health, distance and ping, plus "Go to" and "Bring"
- Multiplayer: activity log for the host and server admins (joins, deaths, building, used toolkit options, admin changes)
- Multiplayer: statistics, player list, Hoverpack and Machine inspect need the toolkit on the server to work fully
- A greeting for Lunar New Year

**Improvements**

- Menu: long player names in the title line are shortened

**Crash prevention**

- Game update protection: options that no longer fit after a game update are locked (red in the menu) instead of risking a crash or a broken save. Your settings are kept
- Sink everything, collectibles on the map and vehicle full speed: extra checks before using game data
- Dimensional depot upload: switching the fast upload off no longer leaves an uploader stuck
- Multiplayer: broken values sent by a modified client are ignored
- Player model: the arms keep the game's material if the Iris material can not be made

**Bug fixes**

- Player model: dying as Iris no longer leaves you stuck at "Press ... to Respawn"
- Multiplayer: "Heal me" now works for joined players
- Multiplayer: joining a game no longer resets your settings or switches off options the host does not allow for good

## 2.0.0 – live (2026-12-20)

**New features**

- Iris page: wings (Off / Angel / Devil / Vector / Prism) on your back while a jetpack or hoverpack is equipped, also seen by the other players. Flying works as before
- Iris page: choose how often she gives tips and takes walks, pauses, when she gets tired and what she reacts to (defaults = as before)
- Player card: sliders for field of view and first person equipment scale (the same settings as in the game's video options)
- Player card: third person view on / off
- Locker: "Player model" section and "Wings" sections above the helmets (Pioneer, Iris small / grown-up, Exo, Scarlet; wing styles), the locker preview shows your choice
- Multiplayer, Teleport page: "Players" panel to teleport to another player or bring one to you. Bringing asks the other player first (accept / decline with a key, Page Up / Page Down by default); "Block teleport requests" is on by default. Both options can be limited in the admin panel

**Improvements**

- Iris has her own page in the menu (Iris button at the top, click again to go back): cards for in game, player model, equipment and wings, bigger buttons and a shorter info text

**Performance**

- Fill / trash list: "Stop all" saves the list once instead of once per job

**Bug fixes**

- Settings, teleports, fill / trash jobs, node purity and node prices are no longer reset when their file is damaged or in use by another program (a damaged file is kept as a .broken copy)
- All nodes impure / normal / pure: switching it off and then loading a save from while it was on (without saving in between) gives the nodes their real purity back
- Dedicated server: "Pause time of day", No cost, No power and No fuel are applied again after a server restart; trash / sink settings no longer stay on items after the server loads another save
- Fill / trash: saved jobs whose machine loads late are no longer dropped, and in multiplayer the list also shows jobs on far away machines once they are loaded
- Admin panel on a dedicated server: two quick clicks no longer undo each other
- Mass upgrade in multiplayer: a refused upgrade now shows a message instead of nothing
- Mass upgrade tool on a dedicated server: the tool now goes into your inventory (the server said "inventory full"); when the admin panel allows it only for admins, players can no longer switch it on or get it
- Multiplayer: landing while respawning or in a vehicle no longer leaves flying switched on
- No fall damage: switching it off gives Blade Runners their own fall damage protection back

## 1.1.9 – live (2026-12-19)

**New features**

- Multiplayer: "Player permissions (Admin Panel)" for the host (on a dedicated server: the game's server admins). For every option: "Only me" or "All". What is "Only me" turns purple for the other players and switches off for them. No cost on "Only me": only the admin builds for free. Own key, set in the panel

## 1.1.8 – live (2026-12-18)

**New features**

- Multiplayer: joined players can use the toolkit too, with a host or on a dedicated server (fly, teleports, items, unlocks, node and mass upgrade, fill / trash, blueprints, Iris look). World settings follow the host. Every player and the server need exactly the same Pioneer Toolkit version
- Items: your own "Give me" amount next to 1 / 10 / 100 / 1000
- Research page: switch for the toolkit's unlock buttons in the MAM and the HUB (on by default)

**Bug fixes**

- Node upgrade: Normal to Pure said "No upgrade cost" on some PCs because the prices were not loaded; if prices are missing, the upgrade window now shows why

## 1.1.7 – live (2026-12-18)

**New features**

- Alternate recipes window (Research browser): unlock locked alternates by category, unresearch learned ones
- Faster build menu (Settings → Performance): opens faster, no stutter while searching. Inspired by Snappy Build Menu by slyfox, thank you!
- Christmas look for the menu (1 December to 15 January), switch it off with the small tree next to the flag
- Error report: after a toolkit error or crash, a report to copy into a GitHub issue (nothing is sent)
- Iris, a chibi companion (Iris button at the top of the menu): tips, cheers for milestones and research, walks
- Play as Iris: small or grown-up Iris as your character (only on your PC)
- Hide gas mask, jetpack / hoverpack and Blade Runners on your character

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
