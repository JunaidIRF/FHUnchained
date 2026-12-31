<div align="center">

<img src="docs/media/logo.webp" width="460" alt="For Honor: Unchained">

**For Honor offline and on LAN, with up to 64 fighters, its own game modes, a move editor and mods.**

[<img src="docs/media/button-download.svg" height="40" alt="Download">](https://github.com/JunaidIRF/FHUCDownloader/releases/latest) [<img src="docs/media/button-patreon.svg" height="40" alt="Support me on Patreon">](https://www.patreon.com/c/junaidirf) [<img src="docs/media/button-gumroad.svg" height="40" alt="Support me on Gumroad">](https://junaidirf.gumroad.com/l/kpstkb)

[**Setup guide**](https://junaidirf.github.io/unchained-docs/) &nbsp;|&nbsp; [**Modding guide**](https://junaidirf.github.io/unchained-docs/modding.html) &nbsp;|&nbsp; [All commands](docs/COMMANDS.md) &nbsp;|&nbsp; [Build it](docs/BUILDING.md) &nbsp;|&nbsp; [Website](https://junaidirf.github.io/#unchained)

<img src="docs/media/big-match.webp" width="840" alt="A big Breach match">

</div>

## Features

<table>
<tr>
<td colspan="2"><img src="docs/media/map-editor.webp" width="100%" alt="Placed objects in a match: a ladder, spikes and fire, then the map editor"><br><b>Map editor</b><br>Fly over the map during a match and build with about 14000 objects of the game: walls, ladders to climb, ice that breaks, spikes and fire that kill.</td>
</tr>
<tr>
<td colspan="2"><img src="docs/media/mixed-looks.webp" width="100%" alt="A Centurion gets a Khatun's helmet, an Aramusha's chest, a Kensei's arms and an Orochi's blade"><br><b>Mixed looks</b><br>Helmet, chest, arms and weapon from any hero on any hero, also hero skins, story characters and soldiers.</td>
</tr>
<tr>
<td width="50%"><img src="docs/media/prop-hunt.webp" alt="Hiding as a crate and a sack, then the seeker finds a barrel with a bomb"><br><b>Prop hunt</b><br>Hide as an object of the map and freeze. The seeker's bomb outlines the props around it.</td>
<td width="50%"><img src="docs/media/survival.webp" alt="A boss wave, the shop, and a fight against five enemies"><br><b>Survival</b><br>Waves of enemies with guardians and bosses, a shop between fights, alone or with friends on LAN.</td>
</tr>
<tr>
<td width="50%"><img src="docs/media/last-man-standing.webp" alt="A brawl of many fighters, then the last two and the win"><br><b>Last man standing</b><br>Everyone against everyone, 16 fighters or more. Watch the others after your fall.</td>
<td width="50%"><img src="docs/media/custom-arcade.webp" alt="A custom arcade quest"><br><b>Custom arcade</b><br>Your own quests: any map, enemies and modifiers, alone or in co-op.</td>
</tr>
<tr>
<td width="50%"><img src="docs/media/moves.webp" alt="A Warden with edited moves"><br><b>Move editor</b><br>Damage, speed, feints and chains of any attack, or whole moves from other heroes.</td>
<td width="50%"><img src="docs/media/card-duel.webp" alt="Five modifier cards to choose from"><br><b>Card duel and mod API</b><br>The loser of a round picks a card. Make modes like this yourself, with menus, HUD and moves, in C.</td>
</tr>
</table>

- **Offline**: story, arcade and every multiplayer mode with bots, saved on your PC
- **LAN**: matches, story and arcade with friends, up to 32v32
- **Bots on demand**: bosses, guardians and guests join a running match

Everything extra is off until you turn it on.

## Get it

Step by step with pictures: **[setup guide](https://junaidirf.github.io/unchained-docs/)**

1. Download `FHUCDownloader_standalone.zip` from the [FHUC Downloader](https://github.com/JunaidIRF/FHUCDownloader/releases/latest).
2. Extract the whole zip and start `FHUCDownloader.exe`.
3. Choose **I have For Honor installed**, or **Download For Honor** (116 GB).
4. If you have it installed, choose one:
   - **Keep my game as it is**: makes a separate folder. About 5 GB more, on the same drive.
   - **Patch this folder directly**: changes the game in that folder. Use a copy.
5. When it's done, press **Play**.

**By downloading or using this mod, you certify that you own a legally purchased copy of the original game.**

LAN, commands and settings: [players' guide](package/README.md). To build it yourself: [docs/BUILDING.md](docs/BUILDING.md).

## More

[How it works](docs/ARCHITECTURE.md) &nbsp;|&nbsp; [Mod API reference](sdk/MODDING.md) &nbsp;|&nbsp; [The in-game tool](docs/IN_GAME_TOOL.md) &nbsp;|&nbsp; [Research notes](research/findings/README.md) &nbsp;|&nbsp; [What is in this repo, contributing](CONTRIBUTING.md)

[GPL-3.0](LICENSE), Copyright (C) 2026 [JunaidIRF](https://junaidirf.github.io). `sdk/` and `examples/` are MIT, `upc_emulator/` is LGPL, see [THIRD_PARTY.md](THIRD_PARTY.md).

<sub>A fan project, not affiliated with or endorsed by Ubisoft. For game build 70.737, not for Ubisoft's online matches. Provided as it is, without any warranty. For Honor is a trademark of Ubisoft Entertainment.</sub>
