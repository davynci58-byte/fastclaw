---
name: security-and-hardening
description: Security-first development. Use when handling user input, auth, data storage, or external integrations. Treat every input as hostile.
---

# Security and Hardening

## The Three-Tier Boundary System

### Always Do
- Validate all external input at system boundaries
- Parameterize all database queries (no concatenation)
- Encode output (XSS prevention — use framework auto-escaping)
- Use HTTPS everywhere
- Hash passwords with bcrypt/scrypt/argon2
- Security headers: CSP, HSTS, X-Frame-Options, X-Content-Type-Options
- httpOnly, secure, sameSite cookies for sessions
- `npm audit` before every release

### Ask First
- New auth flows or auth logic changes
- Storing new categories of sensitive data
- New external service integrations
- CORS configuration changes
- File upload handlers
- Rate limiting changes
- Permission/elevation changes

### Never Do
- Commit secrets to version control
- Log sensitive data (passwords, tokens, credit cards)
- Trust client-side validation as security boundary
- Disable security headers for convenience
- Use eval() or innerHTML with user input
- Store auth tokens in localStorage
- Expose stack traces or internal error details to users

## OWASP Top 10 Prevention
1. **Injection:** Parameterize queries, use ORM
2. **Broken Auth:** Hash passwords (bcrypt, salt rounds ≥12), httpOnly cookies, rate-limit login
3. **XSS:** Framework auto-escaping, DOMPurify if innerHTML unavoidable
4. **Access Control:** Check authorization after authentication — users own their resources
5. **Misconfiguration:** Security headers, CORS to known origins only

## Input Validation
Validate at system boundaries using schema validation (Zod, Joi, etc.). After validation, internal code trusts the types.

## Secrets Management
```
.env.example → committed (template with placeholders)
.env → NOT committed (real secrets)
.gitignore must include: .env, .env.local, *.pem, *.key
```

## Verification
- [ ] npm audit clean
- [ ] No secrets in source code or git history
- [ ] All user input validated at boundaries
- [ ] Auth/authorization on every protected endpoint
- [ ] Security headers present in response
- [ ] Error responses don't expose internals
- [ ] Rate limiting on auth endpoints
