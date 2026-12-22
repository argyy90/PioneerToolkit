# Pioneer Toolkit – Changelog

One entry per version. Status: **in preparation** → **live (date)**.
When a version goes live, mark it live and start a new entry for the next version right away.
Changes are grouped, in this order (leave out empty groups): New features, Improvements, Performance,
Crash prevention, Bug fixes, Localization. The block of a version can be copied 1:1 into the ficsit.app changelog.

---

## 2.0.1 – in preparation

**New features**

- Inventory: "Clear" button next to the trash can removes all items from your inventory after a confirmation (equipment stays). Can be hidden on the Items page and limited in the admin panel
- Session statistics: own window (World page "Statistics", click on the playtime popup or its own key) with playtime, buildings built, items produced, sink points, deaths and distance, for this session or the whole save. Tabs for production (per item and per minute), buildings and your own numbers. Works in multiplayer (needs the toolkit on the server for the game's numbers)
- Settings page: profiles. Keep different sets of settings (e.g. building and exploring) and switch between them in a list; Save keeps your changes in the active profile. Language, key bindings and saved colors stay the same in every profile
- Favorite switches: a star next to every switch (shown on hover) puts it on the new Quick page (star at the top of the sidebar), sorted by dragging. The page also lists your most used switches. Optional quick bar on screen with 1 to 10 switches (favorites, most used or both)
- Multiplayer: "Players" button at the top of the menu opens a player list with everyone in the game: color, host / admin, state (playing, dead, flying, in a vehicle), health, distance, ping and online time, plus "Go to" and "Bring". Needs the toolkit on the server for state, health, distance and online time
- Multiplayer: activity log for the host and server admins ("Activity log" next to "Player permissions"): who joined, left, died, built, dismantled or unlocked what, which toolkit options the players used (also the ones the admin panel refused) and admin panel changes. Filters, search and copy; recorded only when something happens, also saved to Saved/Logs/PioneerToolkit_Activity.log
- Iris: comments on your deaths. After you respawn she says something and counts your deaths in this save (on the Iris page under her moments, can be switched off)
- Iris: personalities. Friendly, sarcastic, calm or chaotic: changes how she talks in tips, cheers, tired moments, falls, power outages and death comments. Chosen on the Iris page, with an example line
- Movement page: "Hoverpack" switch with your own values. "Edit" opens sliders for speed, sprint speed, acceleration, friction and friction up / down (all the way right: you stop at once instead of gliding on) and search radius (up to 1 km). Replaces "Hoverpack range 500 m", which stays on if you had it on. Works in multiplayer (needs the toolkit on the server)
- Factory page: "Extractors on the world grid". New miners, oil and well extractors and geothermal generators are placed on the 1 m world grid instead of the middle of the node, so they line up with foundations on the world grid. Off by default
- Factory page: "Train stations keep running". Freight platforms (items and fluids) keep taking in and giving out while a train is loaded or unloaded. Off by default
- Menu: "N active" button at the top right shows how many options are switched on. A click opens a page with all of them as cards, where you can switch them off, open their filters or mark favorites; a click on a card title opens the page the option is on
- A greeting for Lunar New Year at the top of the screen, shown when you enter a world during the first five days
- Display page: "Machine inspect". A window on the screen with the numbers of the machine you look at: efficiency, clock speed, power, input and output per minute and what it is doing. "Edit" chooses the lines and the background, and lets you drag the window to its place. Off by default. In multiplayer the numbers need the toolkit on the server
- Key bindings: combinations with Ctrl, Shift and Alt (also several at once), mouse buttons and the mouse wheel, e.g. Ctrl+Alt+Wheel up. 4 and Alt+4 can do different things. When you set a key the game uses too, a note says what for. Your current keys stay as they are
- Fly speeds: a key for each speed plus next / previous (Movement page, "Keys" next to Fly). No keys set by default. The key for fly on / off moved there from the Settings page, your key stays
- Key bindings: "Clear all" removes all keys at once (Settings page, or only the fly keys in their panel). Open menu, Node Upgrade and Open chat keep theirs

**Improvements**

- Menu: long player names in the title line are shortened to 20 characters

**Crash prevention**

- Game update protection: at the start the toolkit checks that the game's internal data it uses still looks the same. After a game update, options whose data changed are turned off for that session instead of risking a crash or a broken save: they are red and locked in the menu, and a red line at the bottom of the menu says the game was updated and to check for a toolkit update. Your settings are kept, everything comes back with a toolkit update
- Sink everything, collectibles on the map and vehicle full speed only use the game's tables when they still have the expected type
- Dimensional depot upload: switching the fast upload off at the wrong moment could leave an uploader stuck (it never uploaded again)
- Multiplayer: broken values sent by a modified client (teleport place, hard drive time, fly speed, other settings) are ignored
- Player model: if the Iris arm material can not be made, the arms keep the game's material

**Bug fixes**

- Player model: dying as Iris no longer leaves you walking around with "Press ... to Respawn" and unable to do anything
- Multiplayer: "Heal me" now works for joined players (health jumped to full and straight back)
- Multiplayer: options the host does not allow (e.g. No fall damage) are only off in that game. Your own settings and profiles keep them; before, joining such a game switched them off for good
- Multiplayer: joining a game could reset your own settings, mostly the world options (e.g. belt length, node purity, vehicle speed) and in rare cases all of them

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
