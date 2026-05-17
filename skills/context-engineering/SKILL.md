---
name: context-engineering
description: Feed agents the right information at the right time. Use when starting a session, when output quality degrades, or when switching between tasks.
---

# Context Engineering

Context is the single biggest lever for agent output quality.

## The Context Hierarchy

```
1. Rules files (persistent, project-wide)
2. Spec / architecture docs (per feature/session)
3. Relevant source files (per task)
4. Error output / test results (per iteration)
5. Conversation history (accumulates, compacts)
```

### Level 1: Rules Files
Tech stack, commands, code conventions, boundaries. When in doubt, write it down.

### Level 2: Specs and Architecture
Load only the relevant section, not the whole document. Effective > wasteful.

### Level 3: Relevant Source Files
Before editing: read the file, read related tests, find one example of the same pattern.

### Level 4: Error Output
Feed specific errors, not whole logs. "Test failed at file.ts:42 with TypeError: ..." not 500 lines.

### Level 5: Conversation Management
Start fresh sessions when switching major features. Compact/summarize before critical work.

## Confusion Management

When context conflicts or requirements are incomplete:
1. Name the specific confusion
2. Present options with tradeoffs
3. Wait for resolution before proceeding

**Don't silently fill in ambiguous requirements.**

## Anti-Patterns
- Context starvation → agent invents APIs
- Context flooding → >5,000 lines degrades output, not improves
- Stale context → start fresh session
- Missing examples → include one pattern to follow
- Silent confusion → surface ambiguity explicitly
