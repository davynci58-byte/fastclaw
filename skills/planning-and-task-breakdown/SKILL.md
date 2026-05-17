---
name: planning-and-task-breakdown
description: Break work into small, ordered, verifiable tasks. Use when you have a spec and need to decompose into implementable units. Use when a task feels too large or the implementation order isn't obvious.
---

# Planning and Task Breakdown

Decompose work into small, verifiable tasks. Good breakdown = reliable completion.

## Process

### Step 1: Enter Plan Mode
Read-only. Read spec + relevant codebase. No code during planning.

### Step 2: Map Dependency Graph
What depends on what? Build foundations first.

### Step 3: Slice Vertically
**Bad (horizontal):** All DB → All API → All UI → Connect
**Good (vertical):** One complete feature path at a time (DB + API + UI per slice)

### Step 4: Write Tasks
```markdown
### Task N: [Description]
- **Acceptance:** Specific, testable condition
- **Verification:** Test command, build check, manual step
- **Dependencies:** Task N-1, etc.
- **Size:** XS(1 file) / S(1-2) / M(3-5) / L(5+ = break it down)
```

Break tasks down further if: >1 session, >5 files, "and" in the title, or can't describe AC in ≤3 bullets.

### Step 5: Order and Checkpoint
- Dependencies satisfied first
- Each task leaves system working
- Checkpoints after every 2-3 tasks
- High-risk tasks early (fail fast)

## Verification
- [ ] Every task has acceptance criteria and verification step
- [ ] Dependencies mapped correctly
- [ ] No task > ~5 files
- [ ] Checkpoints between phases
- [ ] Plan reviewed before implementation
