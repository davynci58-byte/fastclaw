---
name: shipping-and-launch
description: Production launch preparation. Use when deploying to production, setting up monitoring, planning staged rollouts, or documenting rollback strategy.
---

# Shipping and Launch

Ship with confidence: every launch is reversible, observable, and incremental.

## Pre-Launch Checklist

### Code Quality
- [ ] All tests pass (unit, integration, e2e)
- [ ] Build succeeds with no warnings
- [ ] Lint and type checking pass
- [ ] Code reviewed and approved
- [ ] No TODO comments, no console.log in production code

### Security
- [ ] No secrets in code or version control
- [ ] `npm audit` clean (no critical/high vulns)
- [ ] Input validation on all user-facing endpoints
- [ ] Auth and authorization checks in place
- [ ] Security headers configured
- [ ] Rate limiting on auth endpoints

### Performance
- [ ] Core Web Vitals within "Good" thresholds
- [ ] No N+1 queries
- [ ] Images optimized (compression, responsive, lazy loading)
- [ ] Bundle within budget
- [ ] Database queries indexed
- [ ] Caching configured

### Infrastructure
- [ ] Environment variables set
- [ ] Database migrations ready
- [ ] DNS/SSL configured
- [ ] Logging and error reporting configured
- [ ] Health check endpoint exists

## Feature Flag Strategy
1. Deploy with flag OFF (code in production, inactive)
2. Enable for team (internal testing)
3. Canary (5% → 25% → 50% → 100%)
4. Monitor at each stage
5. Clean up flag within 2 weeks

## Staged Rollout
```
Deploy to staging → Deploy to production (flag OFF) → Enable for team
→ Canary 5% → 25% → 50% → 100% → Clean up
```

**Roll back immediately if:** error rate >2x baseline, P95 latency >50% baseline, data integrity issues, security vuln.

## Monitoring
Post-launch (first hour): health check ✓, error dashboard ✓, latency dashboard ✓, manual smoke test ✓, logs flowing ✓.

## Rollback Plan (prepare before every deploy)
```markdown
### Rollback Plan
1. Disable feature flag OR `git revert <commit> && git push`
2. Verify rollback (health check, monitoring)
3. Communicate

Time to rollback: flag <1min, redeploy <5min, DB rollback <15min
```

## Verification
- [ ] Pre-launch checklist complete
- [ ] Feature flag configured (if applicable)
- [ ] Rollback plan documented
- [ ] Monitoring dashboards set up
- [ ] Team notified
