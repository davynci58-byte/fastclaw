---
name: code-simplification
description: Simplify code by reducing complexity while preserving behavior. Use when code works but is harder to read than it should be. Use after features work and tests pass.
---

# Code Simplification

Reduce complexity while preserving exact behavior. Goal: easier to understand, modify, and debug.

## The Five Principles

1. **Preserve behavior exactly** — same output for every input, same errors, same side effects
2. **Follow project conventions** — match the codebase, don't impose external preferences
3. **Clarity over cleverness** — explicit > compact when compact requires a mental pause
4. **Maintain balance** — inlining too aggressively removes useful naming; combining unrelated logic creates complexity
5. **Scope to what changed** — default to recently modified code, no drive-by refactors

## Chesterton's Fence
Before removing anything: understand why it exists. Check git blame. If you can't explain its purpose, you're not ready to simplify.

## Signals to Look For

| Signal | Fix |
|--------|-----|
| Deep nesting (3+ levels) | Guard clauses, helper functions |
| Long functions (50+ lines) | Split by responsibility |
| Nested ternaries | if/else chains or lookup objects |
| Boolean flags as params | Options objects, separate functions |
| Generic names (data, result, temp) | Descriptive names |
| Dead code, unused variables | Remove after confirming zero usage |
| Unnecessary abstractions | Inline the wrapper |
| Comments explaining "what" | Delete — code should be clear enough |

## Process
1. Understand before touching (Chesterton's Fence)
2. Identify simplification opportunities
3. Apply changes incrementally — one simplification, test, repeat
4. Verify the result — is it genuinely easier to understand?

**If >500 lines to touch:** automate (codemods, scripts), don't hand-edit.

## Verification
- [ ] All tests pass without modification
- [ ] Build succeeds
- [ ] Each simplification is incremental and reviewable
- [ ] No error handling removed or weakened
- [ ] Simplified code follows project conventions
