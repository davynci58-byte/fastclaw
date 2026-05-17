---
name: doubt-driven-development
description: Adversarial fresh-context review of every non-trivial decision before it stands. Use when correctness matters, when working in unfamiliar code, or when stakes are high.
---

# Doubt-Driven Development

A confident answer is not a correct one. Non-trivial decisions get cross-examined while course-correction is still cheap.

**Non-trivial** = branching logic, crossing module boundaries, asserts unverifiable properties, irreversible blast radius.

## The Process

### Step 1: CLAIM
Name the decision in 2-3 lines:
```
CLAIM: "The new caching layer is thread-safe under read-heavy workload."
WHY IT MATTERS: A race here corrupts user data and is hard to detect in QA.
```

### Step 2: EXTRACT
Smallest reviewable unit: artifact + contract. Strip your reasoning. Handing conclusions biases toward agreement.

### Step 3: DOUBT
Spawn a fresh-context adversarial review:
```
"Adversarial review. Find what is wrong. Assume the author is overconfident.
Look for: unstated assumptions, edge cases, hidden coupling, ways the
contract could be violated, failure modes under unexpected input.

Do NOT validate. Find issues or state you can't find any."

ARTIFACT: <...>
CONTRACT: <...>
```

Do NOT pass the CLAIM. Handing your conclusion biases toward agreement.

### Step 4: RECONCILE
Classify each finding by precedence:
1. **Contract misread** — unclear contract. Fix contract, re-loop.
2. **Valid + actionable** — real issue. Change artifact, re-loop.
3. **Valid trade-off** — real but not worth fixing. Document explicitly.
4. **Noise** — correct under context reviewer lacked.

### Step 5: STOP
Stop when: trivial findings only, 3 cycles done, or user says "ship it."

## Cross-Check
For high-stakes decisions, offer a cross-model second opinion before reconciling.

## Verification
- [ ] Every non-trivial decision named as CLAIM
- [ ] Fresh-context review done (adversarial prompt, not validation)
- [ ] Findings classified against artifact text
- [ ] Stop condition met
