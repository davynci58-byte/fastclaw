---
name: code-review-and-quality
description: Five-axis code review — correctness, readability, architecture, security, performance. Use before merging any change.
---

# Code Review and Quality

Multi-dimensional code review. Every change gets reviewed before merge.

## The Five-Axis Review

### 1. Correctness
- Matches spec/requirements?
- Edge cases handled (null, empty, boundary)?
- Error paths handled (not just happy path)?
- All tests pass? Tests testing the right things?

### 2. Readability & Simplicity
- Clear, descriptive names? (No `temp`, `data`, `result`)
- Straightforward control flow? (No nested ternaries, deep callbacks)
- Could this be done in fewer lines?
- "Clever" tricks that should be simplified?

### 3. Architecture
- Follows existing patterns or justified new ones?
- Clean module boundaries?
- Appropriate abstraction level?
- No circular dependencies?

### 4. Security
- User input validated and sanitized?
- No secrets in code?
- Auth/authorization checked?
- SQL queries parameterized?
- Output encoded (XSS)?
- External data treated as untrusted?

### 5. Performance
- N+1 queries?
- Unbounded loops or data fetching?
- Sync operations that should be async?
- Pagination on list endpoints?

## Change Sizing
- ~100 lines → Good
- ~300 lines → Acceptable for single logical change
- ~1000 lines → Split it

## Review Process
1. Understand the context — what is this change trying to do?
2. Review tests first — they reveal intent and coverage
3. Review implementation — walk through with five axes
4. Categorize findings: *(required)* / **Critical:** / **Nit:** / **Optional:**

## Approval Standard
Approve when it definitely improves code health, even if not perfect.

## Verification
- [ ] All Critical issues resolved
- [ ] All tests pass, build succeeds
- [ ] Verification story documented
