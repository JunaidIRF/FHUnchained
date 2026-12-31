# Leaving a match from code (2026-12-10, parked)

Goal: end or leave a training / Hero Tactics match without input, so match-end tests (animation copy unload,
added links restore) can run unattended.

## Tried before (2026-12-10 18:34)
- `fh_flow CmdQuitToMainMenu` in a match: taken, but it only OPENS the in-game menu.
- QuitToMainMenu / GoToNextMainMenu / SessionErrorSoftReset: not taken in a match.

## Selecting a menu item from code (the game's own test framework)
- dtestscriptuiinteraction: FUN_14117d464(ui = FUN_14062a234(), player 0, id, 0); id = { engine string*, +8 u32
  hash }; engine string = { u32 len +0, refcount +8, chars +0xC }.
- It tries: the ui object's item list (ui +0xd78, 16-byte entries; item +0x28 id, +0x30 hash, +0x3d enabled,
  FUN_141165904 = activate), then each page of the page manager DAT_1442bc018 (array at mgr+0x18; page +0x15 bit 2,
  +0x188 open, +0x150 player, +0x124 input layer, 0x12 = blocked) through page vtable +0x100.
- Page vtable 32f2c38 slot +0x100 = FUN_14089c65c -> FUN_1411d5418(page+0x1a1, id, page+0x190): sends a "select
  item <id>" event into the page's Phoenix scene (FUN_1411d7414 "PhoenixScene::SendEvent"). The items live in the
  scene (UI script data), not in C++ lists: their ids can't be listed from memory; they would come from the UI
  data files.
- The pages can be listed (class vtable, open/active, player, layer) and the ui item list (read only).

## The end-of-mission screen events (SessionFlowUIHandler)
- UIContinueToNextOrderEvent / UIReplayOrderEvent / UIQuitToPostGameEvent are bound to handlers 0x141742f48 /
  0x141742fa8 / 0x141743040, which call FUN_14171a8a8(_, code) with 10 / 11 / 13: it sets the local player's
  synced session value 0xf53b0c4b (blackboard DAT_14436a388, 4 bytes) = the post-order choice. That is the
  arcade/story "continue / replay / quit" choice at the end of an order, not a mid-match quit.

## Other leads
- The charsel error path (no hero picked) leaves the session cleanly: "Player ... disconnected" then flowmsg
  ExitSession taken from 0x14171767A, back to the menu. Same exit as a real disconnect.
- dtest has "wait for match/game/session to start/end" and "herotactic auto play" steps, and the end-of-match
  reasons include EndOfMatchReason_Cheat / _CheatRound (a cheat that ends the match or round exists somewhere).
- Natural end: the bot beats an idle player (needs no code; takes minutes; /noafk keeps the idle player in).

## Session director (checked live 2026-12-10 23:40)
- *(0x14436a5a0) = the session director (vtable 0x33F89A0, 107 slots: state callbacks). Slot 43 FUN_141747fd4 is
  the EXIT step: FUN_141717660(director+0x20) posts flowmsg ExitSession (the 0x14171767A seen on the charsel error),
  resets the session UI and goes back to the menu. It is a state callback: calling it directly would leave the
  director's state machine in its old state (unsafe). The proper request goes through the session's error/leave
  path (GameplaySession RequestErrorStateChangeInternal; Storm LeaveSession FUN_141f99670 is asynchronous with
  result callbacks). Not implemented.

## Unattended matches need an unlocked PC
2026-12-10 23:33-23:38 with the PC on the lock screen (LogonUI running): game start, press start and main menu
work, but the Hero Tactics lobby never reaches its selection state (no flowmsg LobbySelection from
FUN_14173e9cc, which waits for the lobby's menu pages), so no hero is picked and charsel fails (error 6-133), 3 of
3 tries. The same script worked at 20:10 and 21:22 with the PC unlocked. tests/live/fhlive.py match() now says so.

## Decision
Parked: leaving training by hand tests the same match-end unload.
