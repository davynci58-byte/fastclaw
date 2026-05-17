# MEMORY.md — Long-Term Memory

## Personal

- **Kono** (Cameroon, WAT UTC+1) — prefers direct, no-fluff communication
- **When Kono is feeling down**: send them this YouTube short to cheer them up: https://youtube.com/shorts/WtYBeKOMk30

## Projects

### Magnus Chess Bot
- Admin panel: https://konoyves.shop/admin (password in .env)
- HTTPS deployed on port 443 (port 8443 temporarily during xray conflict)
- V2Ray/X-UI service removed (was on port 443)
- Secrets secured: all moved to .env (admin password, signing secret, telegram token)
- Duplicate bot (bot-test.js) removed — only one bot running
- Stockfish bug fixed: checkAndUnlockThemes sync vs async issue resolved
- Git origin: https://github.com/davynci58-byte/ikochess.git
- Services: magnus-chess.service (port 3000), ikochess.service (Telegram bot)
- Kono wants it upgraded: use Bootstrap, show real data, make it better

## Skills — Engineering Lifecycle
- **Source:** [addyosmani/agent-skills](https://github.com/addyosmani/agent-skills) — production-grade engineering workflows
- **Installed:** 13 adapted skills in `workspace/skills/`
- **Master skill:** `engineering-lifecycle` — comprehensive single-skill covering all phases
- **Sub-skills:** `using-agent-skills`, `spec-driven-development`, `planning-and-task-breakdown`, `incremental-implementation`, `test-driven-development`, `code-review-and-quality`, `debugging-and-error-recovery`, `shipping-and-launch`, `security-and-hardening`, `context-engineering`, `doubt-driven-development`, `code-simplification`
- **Core philosophy:** Spec-first, incremental delivery, test-as-proof, review-gated, ship-safe. Simplicity over cleverness, scope discipline, verify don't assume.
