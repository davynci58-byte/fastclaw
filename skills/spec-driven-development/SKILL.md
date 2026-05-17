---
name: spec-driven-development
description: Write structured specs before coding. Use when starting a new project, feature, or significant change with no existing specification. Covers requirements, success criteria, and boundaries.
---

# Spec-Driven Development

Write a spec before code. The spec is the shared source of truth.

## Process

### Phase 1: Specify
Ask clarifying questions until requirements are concrete. Surface assumptions immediately:

```
ASSUMPTIONS I'M MAKING:
1. [assumption about tech/scope/architecture]
→ Correct me now or I'll proceed.
```

**Spec template:**
```markdown
## Spec: [Feature Name]

### Objective
What and why. User stories / acceptance criteria.

### Tech Stack
Framework, language, key dependencies.

### Commands
Build, test, lint, dev — full executable commands.

### Project Structure
Source, test, and doc locations.

### Code Style
One real snippet + key conventions.

### Testing Strategy
Framework, locations, coverage, levels.

### Boundaries
- Always: [run tests, follow naming, validate inputs]
- Ask first: [schema changes, new deps, CI config]
- Never: [commit secrets, edit vendor dirs, skip verification]

### Success Criteria
Specific, testable conditions for "done."

### Open Questions
Unresolved items needing input.
```

### Phase 2: Plan → Phase 3: Tasks → Phase 4: Implement
See `incremental-implementation` skill. Validate with human at each phase gate.

## Verification
- [ ] Spec covers all six core areas (objective, stack, commands, structure, testing, boundaries)
- [ ] Success criteria are specific and testable
- [ ] Always/Ask/Never boundaries defined
- [ ] Spec committed alongside code
