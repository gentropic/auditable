# Bugs the manual found

Writing each procedure against the program finds what reading the code doesn't. A bug goes here when found; it's
fixed in the same stretch of work, and the line says how.

| # | Found writing | What | Fixed |
|---|---|---|---|
| 1 | ch. 2, the slope | A tall, narrow net panel (an account open beside it) puts the text in columns under the net; the columns were filled greedily, so the first held one short block and the last the rest -- the slope's count ("8 of 195 4.1%") fell off the bottom | `pf_place` (core/net.c) finds the least height the blocks fit in, in order, and places them by it: the columns balance, the net keeps more room |
| 2 | ch. 2, the menus | Two "reports": Analysis > Report... opened the layer's statistics (a tab titled Statistics), File > Save the report writes the document's report -- a newcomer meets one word for two things; and the "..." promised a dialog that never came | STAR93: the item is Analysis > Statistics (no dots); ch. 8 says so. STAR30's menu ("~Report...", its window "Report") to follow with the DOS chapter, identity re-recorded then |
