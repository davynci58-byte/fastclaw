---
name: test-driven-development
description: Write failing tests before code. Use when implementing logic, fixing bugs, or modifying behavior. Tests are proof — "seems right" is not done.
---

# Test-Driven Development

```
RED (write failing test) → GREEN (minimal code to pass) → REFACTOR (clean up, tests stay green)
```

## Bug Fixes: The Prove-It Pattern
1. Write a test that reproduces the bug (test FAILS → bug confirmed)
2. Implement the fix
3. Test PASSES → bug fixed, regression guarded

## Test Principles

- **Test state, not interactions** — assert on outcomes, not which methods were called
- **DAMP over DRY in tests** — each test tells a complete story, duplication is acceptable for readability
- **Prefer real implementations > fakes > stubs > mocks** — mock only at slow/non-deterministic boundaries
- **Arrange-Act-Assert** — set up, perform action, verify outcome
- **One assertion per concept** — each test verifies one behavior
- **Descriptive names** — `it('rejects tasks with empty titles')` not `it('works')`

## Test Pyramid
```
      ╱╲
     ╱  ╲      E2E (~5%)
    ╱────╲
   ╱      ╲    Integration (~15%)
  ╱────────╲
 ╱          ╲  Unit (~80%)
╱────────────╲
```

## Anti-Patterns to Avoid
- Testing implementation details (breaks on refactor)
- Flaky tests (timing, order-dependent)
- Mocking everything (tests pass, production breaks)
- No test isolation
- Skipping tests to make suite pass

## Verification
- [ ] Every new behavior has a test
- [ ] All tests pass
- [ ] Bug fixes include reproduction test that failed before fix
- [ ] Test names describe the behavior
- [ ] No tests skipped or disabled
