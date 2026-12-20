# Sandbox follow-up

The search and filter state lives in DuckPlayerController and DuckSandbox.cpp. DuckSandboxCatalog.cpp maps live synergy contributions to tags, keywords and sort order. DuckHUD.cpp draws the controls. Config/Balance/Relics.ini contains the item text.

1. Start the rebuilt editor and open Sandbox in L_DuckArena. Check the layout at 1280 × 720, including the longest descriptions, the bottom row and no results.
2. Test slash and Ctrl+F with "briar", "prism", "thermal shatter" and "overload". Check that B and P type while focused, Enter ends editing, and B resumes afterward. Verify the two tabs keep separate queries.
3. Check Fire and Frost together using Any, then All. Check Owned while adding and removing stacks. Exercise A–Z, rarity and synergy order, then clear filters. Check that gear still equips.
4. Add regression coverage for these actions and capture screenshots. Review search ranking for exact matches and descriptions that mention other elements.
