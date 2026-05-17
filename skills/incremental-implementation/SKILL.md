---
name: incremental-implementation
description: Build in thin vertical slices — implement, test, verify, commit, repeat. Use for any multi-file change. Prevents tangled messes and makes debugging cheap.
---

# Incremental Implementation

Build in thin vertical slices. Each increment leaves the system in a working, testable state.

```
Implement → Test → Verify → Commit → Next slice
```

## Rules

**Rule 0: Simplicity First.** What's the simplest thing that works? Would a senior engineer say "why didn't you just..."

**Rule 0.5: Scope Discipline.** Touch only what the task requires. If you see something to fix outside scope → note it, don't fix it.

**Rule 1: One thing at a time.** Each increment changes one logical thing.

**Rule 2: Keep it compilable.** Project must build after each increment.

**Rule 3: Feature flags** for incomplete features being merged to main.

**Rule 4: Safe defaults.** New code defaults to disabled/conservative behavior.

**Rule 5: Rollback-friendly.** Each increment independently revertable. DB migrations need rollback migrations.

## Slicing Strategies

- **Vertical (preferred):** One complete end-to-end path per slice (DB + API + UI)
- **Contract-first:** Define types/interfaces first, then parallelize backend + frontend
- **Risk-first:** Tackle riskiest piece first — if it fails, discover early

## Increment Checklist
- [ ] Change does one thing completely
- [ ] All existing tests pass
- [ ] Build succeeds
- [ ] Type checking passes
- [ ] New functionality verified
- [ ] Changes committed with descriptive message
