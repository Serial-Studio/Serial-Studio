---
spec: 0129-polar-licensing
title: Polar License Activation
status: done         # closed 2026-12-17, open checks in spec 0136
created: 2026-11-28
author: Alex Spataru
---

# Spec 0129 — Polar License Activation

> **Closed 2026-12-17.** The work is on master, but AC1, AC2, AC3, AC5, AC6 were never fully
> confirmed. They move to the blocking list of [spec 0136](../0136-release-4-3-0/spec.md).

> **Step 1 of 2 — what, why, and the design.** Everything above **Design** is readable without
> the codebase: no file paths, no class names, no signal wiring. Gate: do not start
> `/ss-implement` until a human marks this `approved`. It is the only gate.

## Problem / Motivation

Lemon Squeezy stops processing payments on 2027-03-31. The store moves to Polar, whose migration
tool carries each customer's license key, its expiry and its activated devices across. A shipped
build asks only Lemon Squeezy about a key, so it cannot activate a key bought on Polar, and once a
subscription is switched to Polar its key lives there and Lemon Squeezy reports the subscription as
cancelled. Polar's guide is explicit: ship the app update before switching any subscription.

## Goals

- A key bought on Polar activates, validates and deactivates in the app.
- A key that moved from Lemon Squeezy keeps working on its activated devices with no action from
  the customer, and without a new key.
- A key still held only by Lemon Squeezy keeps working exactly as it does today.
- A commercial configure and CI accept the build key before and after it moves.

## Non-Goals

- Renaming the licensing class, its QML name or its API commands.
- Offline activation certificates: the signing backend validates against Lemon Squeezy and changes
  in its own repository.
- The website, the in-app purchase links and the affiliate pages: `store.serial-studio.com` can be
  repointed when new sales move.
- Plan names per Polar benefit; a Polar key is labelled "Pro". Entitlement never depended on it.
- Removing the Lemon Squeezy path; that follows the shutdown.

## Requirements

1. **R1** — Activation asks Polar first. A key Polar holds is activated there, bound to this
   device's fingerprint.
2. **R2** — When Polar does not know the key, activation and validation ask Lemon Squeezy and
   behave as they do today.
3. **R3** — When Polar reports a key as revoked or expired, or refuses an activation, the app
   treats that as final and does not ask Lemon Squeezy.
4. **R4** — When Polar cannot be reached or answers with anything else, the app treats it as an
   outage: the cached license keeps its 30-day grace period.
5. **R5** — A device activated on Lemon Squeezy keeps its seat after the key moves; a device
   Polar does not hold a seat for takes one on its next validation, without a prompt.
6. **R6** — Only a key from the Serial Studio organization on Polar unlocks the app.
7. **R7** — Deactivation releases the seat on the provider that holds it.
8. **R8** — A license key longer than 36 characters (a prefixed Polar key) is accepted.
9. **R9** — The configure-time license check passes for a key on either provider.
10. **R10** — The privacy policy names both licensing services.

## Acceptance Criteria

- [ ] **AC1** (R1, R8) — A key bought through a Polar checkout activates; the license dialog shows
      the customer and the seat limit. Maintainer, after the catalog import.
- [ ] **AC2** (R2) — A Lemon Squeezy key not yet on Polar activates and validates. Maintainer, any
      current key before the import.
- [ ] **AC3** (R5) — After the benefits step of the import, a device activated before it validates
      at launch and consumes no extra seat. Maintainer, with the build key: Polar's activation
      list for the key shows the same count before and after.
- [x] **AC4** (R3, R4, R6) — `ctest -R polar_license` passes.
- [ ] **AC5** (R7) — Deactivating a Polar-held license frees the seat in Polar's dashboard.
- [ ] **AC6** (R9) — A commercial configure prints "License validated with Polar" for a moved key
      and "License validated with Lemon Squeezy" for one that has not moved.
- [x] **AC7** (R8) — `tests/integration/test_licensing.py` accepts a prefixed key.
- [x] **AC8** (R10) — `documentation-verify.py` is clean on the privacy policy.

## Constraints & Invariants

- A valid license is never cleared because Polar does not know the key, or cannot be reached.
- Shipped builds cannot be patched: the release carrying this must be out before any subscription
  is switched, because the switch cannot be undone.
- Licensing surface: own commit, behaviour named in chat before it lands.
- `activatedChanged` fires only on a real transition; `requestFinished` exactly once per request.

## Premise Check

- **Question:** can a desktop client ask Polar about a key with no secret, and tell "not on Polar"
  from "revoked"?
- **Measured:** 2026-11-28, `POST api.polar.sh/v1/customer-portal/license-keys/validate` and
  `/activate` with no token and a made-up key: HTTP 404 `{"error":"ResourceNotFound","detail":"Not
  found"}` in 0.2 s, with and without `Polar-Version: 2026-10`; a non-UUID activation id: 422.
  Polar's migration guide documents "License key is no longer active." and "License key has
  expired." as the 404 details for a key it holds. The field names come from Polar's OpenAPI
  document read the same day.
- **Verdict:** holds. Not measured, because no key exists on Polar yet: the reply for a real
  granted key, and whether a migrated activation's label equals the Lemon Squeezy instance name.

## Design

### Approach

Considered: **A, provider facade** (an interface with two clients; clean, about 900 lines and a
rename through QML and the API); **B, backend as license authority** (the cloud backend answers
for both providers; breaks the assumption that the app talks to the provider, and puts our server
in every launch); **C, translate at the edge** (chosen). A pure translation unit classifies each
Polar reply and rewrites a Polar key into the document shape the existing rule chain and encrypted
cache already read, tagged `"provider": "polar"`. The licensing class asks Polar first and keeps
its three Lemon Squeezy requests as fallbacks. The smallest version, Polar only with no fallback,
drops R2 and locks out every customer who has not moved.

### Affected files

| File | Change | ± lines |
|------|--------|---------|
| `app/src/Licensing/PolarLicense.h/.cpp` | new: requests, verdicts, normalized documents | +300 |
| `app/src/Licensing/Polar.h/.cpp` | Polar-first flow, shared `post()`, store check | +140 |
| `app/src/API/Handlers/LicensingHandler.cpp` | error text | +2 |
| `app/qml/Dialogs/LicenseManagement.qml` | seat label when usage is unknown | +7 |
| `app/CMakeLists.txt`, `CMakeLists.txt` | sources; Polar-first configure check | +40 |
| `app/tests/tst_polar_license.cpp`, `app/tests/CMakeLists.txt` | unit suite | +300 |
| `tests/integration/test_licensing.py` | key-length rule | +10 |
| `doc/help/Privacy-Policy.md`, `doc/claude/directory-map.md` | both providers | +8 |
| **Total** | code / tests / docs | about +490 / +310 / +10 |

### Hotpath & threading impact

- **Touches the hotpath?** No.
- **New cross-thread signal/slot?** No; replies arrive on the GUI thread as before.
- **New input to a cached hotpath flag?** No.
- **Timestamp ownership** — unchanged.

### Data model, API and UI

The cached license document gains `provider`, `meta.organization_id` and `meta.benefit_id` for a
Polar key; a Lemon Squeezy cache is read unchanged. No API command changes. The license dialog
shows "Up to N devices" when the provider does not report usage.

### Tradeoffs

| Decision | Options | Chosen + why |
|----------|---------|--------------|
| Polar outage during validation | ask Lemon Squeezy / treat as outage | outage: a key refunded on Polar often still validates on Lemon Squeezy |
| Stored activation with another label | refuse / trust / take a new seat | new seat: refusing locks out every migrated device if labels differ, trusting drops the device binding |
| Deactivate answered 404 | error / released | released: Polar holds no such seat, and an error would leave the user unable to sign out |
| API version | pinned `2026-10` / unversioned | pinned: a shipped build cannot follow a schema change |

### Risks

- If migrated activations do not carry the instance name as their label, each migrated device
  takes a second seat, and a customer already at the limit is refused. Check AC3 before release.
- Polar rewording its two 404 details turns a revoked key into "ask Lemon Squeezy" until the old
  provider shuts down.
- Three sequential requests at launch for a customer who has not moved (two to Polar, one to
  Lemon Squeezy), each with a 15 s timeout.

### Tests

- AC4: `app/tests/tst_polar_license.cpp` (13 cases, Pro configure only).
- AC7: `pytest tests/integration/test_licensing.py`.
- AC1-AC3, AC5, AC6: maintainer observations listed above.

## Open Questions

- Offline certificates for keys held only by Polar need the backend change before the first
  Lifetime sale on Polar.
