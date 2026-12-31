# Starting a match without input (2026-12-10)

Done since: `fhlive.py match` starts Hero Tactics (fh_flow HeroTactics, then !charsel).

## Works (unattended, tests/live/fhlive.py)
- `python tests/live/fhlive.py start` then `menu`: game start -> press start passed by code -> main menu in ~90 s.
  fh_autostart (src/features/flowcmd.c) hooks FUN_140d17a6c ("which controller pressed Start", single caller: the boot
  sequencer FUN_140d1886c, state +0x34, step 3) and answers controller 0 once. The game then runs its normal flow:
  PressStartEnd, ExitPressStart, firstflow state 15, MainFlow, EngineStarted, landing page, WMMState_Active_MainMenu.
- `fh_flow <Name>` posts any flow message by name (hash = standard crc32 of the name).
- `fh_flow MainFlowTrainingArena` from the main menu is taken (enters MainFlow > TrainingArena).

## The menu flow map (research/ghidra/fsm_edges.py <builder rva> [regex])
- FUN_1416abf04 = top-level game flow builder (135 transitions). From MainFlow: MainFlowTrainingArena -> entry
  TrainingArena; MigrateToArena -> entry TrainingSession; MigrateToCustomMatch -> CustomGameSession; MigrateToArcade;
  MigrateToCampaign; HeroTactics; LandingPage: SoloPlayer -> CampaignMap, Multiplayer -> WorldMap.
- FUN_1416ba6bc = Way of the Warrior (training menu): RootTrainingMenu: Training -> TrainingArena, EnterSession ->
  TrainingSession, TrainingMedia, HeroTacticsLobby.
- FUN_1416c24a0 = training arena lobby: EnterSession -> TrainingSession, TrainingArenaSelectBot -> ArenaBotSelection,
  TrainingArenaSelectMap -> ArenaMapSelection, TrainingArenaLobby.

## Does not work yet
- Posting EnterSession in the arena lobby: taken, menus close, world map goes WMMState_WaitingForGameToLoad and
  stays: no game session was created (the lobby's Start creates it first; the session then migrates the flow).
- PracticeMode / GoToTraining / PressStartEnd: not taken where tried.
- FUN_1418a6fe4 (called from FUN_141784c04 <- FUN_14178467c <- FUN_14047f1f0) posts the migrate message from the new
  session's mode code: "DLP" -> MigrateToArena (training), else custom match / arcade ("ARC") / others. The mode code
  comes from game data, so the creating code can't be found by the string.

## Next leads
1. dtest (the game's own automated test framework is in the retail exe: 45 scripts, herogameplay\dtest\scripts):
   UI interaction selects a menu item by id from code: FUN_14164d738(obj) -> FUN_14117d464(ui = FUN_14062a234(),
   player 0, id, 0). id = { +0 engine string* (len at +0, chars at +0xC), +8 u32 hash }; FUN_14117d464 walks the open
   pages (DAT_1442bc018: count FUN_140891844, page FUN_140891820(mgr, i); page vtable +0x100 = select item by id)
   and the current page's items (+0x28 id string, +0x30 hash). To use it: list the item ids of the open pages live
   (walk DAT_1442bc018), then select the training lobby's start item -> the game creates the session itself.
2. Hook the session creation the lobby uses (the DLL already hooks CreateLanSession FUN_140e3ac24 and logs
   "session matchmaking from <caller>"): run a training once by hand with logs on to get the caller chain.
3. Other dtest scripts worth a look later: dtestscriptmovesimulation.cpp (make fighters perform moves),
   dtestscriptactordecisionrootsetautoplay.cpp, dtestscriptexpectmenu.cpp, dtestscriptfsm.cpp ("Unable to get '%s'
   state within timeout"), dtestscriptrequestcheat.cpp.
4. (2026-12-11) For a custom match with bots (big-match tests): FUN_14117d464(ui, player, id, 0) first tries the ui
   object's items (ui +0xd78, id at item +0x28, hash +0x30), then each open page of player 0 via FUN_14088ecd4 ->
   page vtable +0x100 (select by id; ids come from the page's UI script).
