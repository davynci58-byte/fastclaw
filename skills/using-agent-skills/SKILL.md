---
name: using-agent-skills
description: Meta-skill that maps incoming engineering tasks to the right workflow skill. Use when starting a session, when you need to discover which skill applies, or when deciding how to approach an engineering task.
---

# Using Agent Skills

This meta-skill routes engineering work to the appropriate development phase skill.

## Skill Discovery

```
Task arrives
    │
    ├── Vague idea/need refinement? ──→ engineering-lifecycle (Phase 1a: idea-refine)
    ├── New project/feature/change? ──→ engineering-lifecycle (Phase 1b: spec-driven)
    ├── Have a spec, need tasks? ──────→ engineering-lifecycle (Phase 2: plan)
    ├── Implementing code? ────────────→ engineering-lifecycle (Phase 3: build)
    │   ├── UI work? ─────────────────→ Phase 3e: frontend-ui
    │   ├── API work? ────────────────→ Phase 3d: api-design
    │   ├── Framework-specific code? ─→ Phase 3c: source-driven
    │   └── Stakes high / uncertain? ─→ Phase 7: doubt-driven
    ├── Writing/running tests? ────────→ engineering-lifecycle (Phase 4a: TDD)
    ├── Something broke? ──────────────→ engineering-lifecycle (Phase 4b: debugging)
    ├── Reviewing code? ───────────────→ engineering-lifecycle (Phase 5: review)
    ├── Security/performance concerns? → engineering-lifecycle (Phase 7: cross-cutting)
    ├── Committing/versioning? ────────→ engineering-lifecycle (Phase 6b: git)
    ├── CI/CD pipeline work? ──────────→ engineering-lifecycle (Phase 6b: CI/CD)
    └── Deploying/launching? ──────────→ engineering-lifecycle (Phase 6: ship)
```

## Lifecycle Sequence

For a complete feature, flow through phases in order:

```
1. Idea Refine       → Phase 1a
2. Spec-Driven       → Phase 1b
3. Plan & Break Down → Phase 2
4. Build Increments  → Phase 3
5. Test              → Phase 4a
6. Review            → Phase 5
7. Ship              → Phase 6
```

Not every task needs every phase. A bug fix needs: debug → test → review → ship.

## Core Rules

1. Check for an applicable skill before starting work
2. Skills are workflows, not suggestions — follow steps in order, don't skip verification
3. Multiple skills can chain: idea-refine → spec → plan → build → test → review → ship
4. When in doubt, start with a spec
