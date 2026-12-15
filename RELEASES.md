# Pioneer Toolkit – Versionsverlauf

Pro Version ein kurzer Eintrag. Status: **in Vorbereitung** → **live (Datum)**.
Sobald eine Version live ist: Status auf live setzen und sofort einen neuen Eintrag für die nächste Version anlegen.
Der englische Changelog für ficsit.app steht jeweils unter „ficsit-Changelog“.

---

## 1.1.3 – in Vorbereitung

Commits 8958ff9 … 5dc66d6 (14.–15.12.2026)

- Fluggeschwindigkeits-Namen (slow/medium/fast/insane) in allen Menüsprachen
- Teleports per Ziehen sortieren, markierte bleiben oben; neue Teleports bekommen den nächsten freien Namen
- Item-Favoriten-Panel: Favoritenleiste per Ziehen sortieren
- Performance: Prüfungen bei Änderungen statt per Timer, Menü baut schneller (Item-/Forschungslisten virtuell), keine Abfragen pro Frame für Schalter/Tabs/Knöpfe
- Absturzschutz: Start erst nach dem Laden der Welt
- Bugfix: möglicher Absturz beim Node Upgrade nach dem Laden
- Bugfix: kein Flackern bei Favoriten/Teleports

ficsit-Changelog:
```
- New feature: fly speed names (slow, medium, fast, insane) in all menu languages
- New feature: sort teleports by drag & drop; starred teleports stay on top in favorites bar order
- New feature: Favorites panel in the Items page – sort the favorites bar by drag & drop
- New feature: new teleports get the next free default name
- Performance: checks run when something changes instead of on timers
- Performance: much faster menu build (item grid and research lists only build visible rows) and no per-frame checks for switches, tabs and buttons
- Crash prevention: the toolkit waits until the world has finished loading before it starts
- Bug fix: possible crash when Node Upgrade restored nodes on load
- Bug fix: no flicker when favorites or teleports change
```

## 1.1.2 – live (14.12.2026)

- Fluggeschwindigkeits-Editor (Geschwindigkeit pro Stufe, bis 1000 m/s)
- Absturzschutz Multiplayer: weltverändernde Funktionen nur für den Host, Dedicated Server sicher
- Bugfix: Enter im Maschinenfenster öffnete bei aktivem Toolkit-Chat den versteckten Spiel-Chat

## 1.1.1 – live (14.12.2026)

- 13 Sprachen (Menü übersetzt, folgt der Spielsprache oder per Flaggen-Knopf wählbar)

## 1.1.0 – live (14.12.2026)

- Hoverpack-Reichweite 500 m, Jetpack-Treibstoff wählbar bei No cost
- Größe der Bildschirmleisten einstellbar, Leisten hinter dem Pause-Menü
- Performance-Graph, weicher Farbverlauf oben

## 1.0.0 – live (13.12.2026)

- Erste Veröffentlichung
