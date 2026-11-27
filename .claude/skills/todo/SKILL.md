---
name: todo
description: Read and update the DS2Fix to-do list (docs/TODO.md). Use whenever the user says "add to todo", "todo:", "what's in the todo", "what do we have left", asks to drop/finish/move an item, or when a to-do item gets done or started.
---

# DS2Fix to-do list

`docs/TODO.md` (repo D:\dev\DS2Fix) is the single source of truth for open work. Don't keep to-dos anywhere
else (not in memory files, not only in chat).

## Sections
- **In progress**: someone (an agent or I) is working on it now; name the branch.
- **Before 1.0**: needed for the 1.0 release (see the roadmap in memory / README).
- **After 1.0**: features planned for 1.x.
- **Low priority**: real issues that can wait (vanilla bugs, polish).
- **Done (recent)**: the last few finished items; prune old ones when the list gets long (git history keeps them).

## Adding ("todo: ...", "add to todo ...")
1. Read `docs/TODO.md`.
2. If an item already covers it, extend that item instead of adding a duplicate.
3. Write one `- [ ]` line in the right section: a bold short name only if helpful, then what the user wants in
   their terms, decisions they made, and the date asked `(YYYY-MM-DD)`. Default section: After 1.0 for new
   features, Before 1.0 for bugs/polish in existing features, Low priority for vanilla bugs.
4. If details are missing (when it happens, which screen), add the item anyway and ask one short question; put
   the answer into the item later.
5. Tell the user in one or two lines what was added and where.

## Listing ("what's in the todo?")
Read the file and give a short grouped summary (In progress / Before 1.0 / After 1.0 / Low priority). Don't
dump the raw file. Mention anything waiting on the user (a decision, a test).

## Starting / finishing / dropping
- Starting work (agent launched): move the item to **In progress** with the branch name.
- Finished and confirmed by the user in game: move it to **Done (recent)** as `- [x]` with the date. Not
  confirmed yet: keep it in In progress and note what the user must check.
- Dropped by the user: delete the line (say so in the reply).

## Committing
`docs/TODO.md` lives on the current working branch (usually test/v05). Commit changes to it together with other
work, or on their own with a short message like `todo: add aim camera option`. Never commit only to update it
while an agent merge is in progress (check `git status` first).
