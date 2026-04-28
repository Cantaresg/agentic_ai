# Bug List

Use this file to track defects and suspicious behaviors. Prefer one entry per bug; link PRs or commits in **Notes** when fixed.

## Template

| ID | Status | Severity | Summary | Repro | Expected | Actual | Notes |
|----|--------|----------|---------|-------|----------|--------|-------|
| BUG-001 | open | low | Example | Steps… | Should… | Instead… | |

**Status**: `open` · `investigating` · `fixed` · `wontfix`  
**Severity**: `blocker` · `high` · `medium` · `low`

---

## Active bugs

| ID | Status | Severity | Summary | Repro | Expected | Actual | Notes |
|----|--------|----------|---------|-------|----------|--------|-------|
| BUG-001 | investigating | medium | TeaCache fails to import due to missing `precompute_freqs_cis` symbol | Install/load TeaCache on latest Matrix ComfyUI stack; restart | TeaCache nodes load with no import errors | Startup import errors from `custom_nodes/teacache` (`comfy.ldm.lightricks.model` or `torch` symbol mismatch) | Workaround: keep TeaCache disabled and use baseline Wan workflow without TeaCache until compatible versions are identified. |

---

## Fixed bugs

| ID | Fixed in | Summary |
|----|----------|---------|
| — | — | *None yet.* |

---

## Suspected / watchlist (not fully confirmed)

- **API mismatch after upgrade**: History parsing fails until client updated.
- **Template drift**: Patched fields no longer match node input names after Manager update.
