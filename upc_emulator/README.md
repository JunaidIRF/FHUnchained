# upc_r2_loader64.dll

An offline version of Ubisoft's client library: it answers the game's questions ("who is playing", "is this owned", "where are the saves") from
`uplay_r2.ini` and local files, without Ubisoft Connect and without a network.

It is a C version of **Goldberg uplay r2 Open Source v0.0.2 by Mr Goldberg**, changed for For Honor (all 112 exports the game's library has). Like the
original it is under the **GNU LGPL, version 3 or later** (`LICENSE`, with the GPL it refers to in `COPYING.GPL`), not under the licence of the rest of this repo.

## Is it needed?
Maybe not. The mod itself is `version.dll`. In a test on 2026-12-19 the game also started, reached the menu and played a match with Ubisoft's original
`upc_r2_loader64.dll` and no Ubisoft Connect running. Not tested that way: the story, LAN, and a PC that never had Ubisoft Connect. The packages
ship this one.

It is for people who own the game. It gives you no game files and no access to Ubisoft's servers.

## uplay_r2.ini
Next to the DLL: `Username`, `UserId` (any GUID; the launcher makes a random one for each PC, so two LAN players never share one), `SavePath`.
The ID in the source code is the default of the original project.
