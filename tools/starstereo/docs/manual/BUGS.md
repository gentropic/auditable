# Bugs the manual found

Writing each procedure against the program finds what reading the code doesn't. A bug goes here when found; it's
fixed in the same stretch of work, and the line says how.

| # | Found writing | What | Fixed |
|---|---|---|---|
| 1 | ch. 2, the slope | A tall, narrow net panel (an account open beside it) puts the text in columns under the net; the columns were filled greedily, so the first held one short block and the last the rest -- the slope's count ("8 of 195 4.1%") fell off the bottom | `pf_place` (core/net.c) finds the least height the blocks fit in, in order, and places them by it: the columns balance, the net keeps more room |
| 2 | ch. 2, the menus | Two "reports": Analysis > Report... opened the layer's statistics (a tab titled Statistics), File > Save the report writes the document's report -- a newcomer meets one word for two things; and the "..." promised a dialog that never came | STAR93: the item is Analysis > Statistics (no dots); ch. 8 says so. STAR30's menu ("~Report...", its window "Report") to follow with the DOS chapter, identity re-recorded then |
| 3 | ch. 3, the window's parts | A squarish net panel (440 x 470: an account beside it, the console below) kept the text beside the net, leaving the net a third of the panel | `net_figure` (core/net.c) puts the text below whenever that gives a net bigger by an eighth; wide places (the exports, the DOS screens) keep it beside -- identity unchanged |
| 4 | ch. 3, the console | One result, two names: Find Sets from the menu made "Sets - JOINTS.CSV", `sets auto` made "Sets" (Compare, Set spacing the same); and `report` named its tab "Report" where the menu's is "Statistics" | the tools' results are named as the console names them ("Sets", "Compare", "Set spacing": a result is under its layer already); the console's `report` tab is "Statistics" |
