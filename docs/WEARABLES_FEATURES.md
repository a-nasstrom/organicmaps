# Wearables: feature specs

The behavior of the watch app's features, precise enough to maintain them, to catch regressions and
to reimplement them on another watch platform (Wear OS). The plan of the next ones is in
[WEARABLES_PLAN.md](WEARABLES_PLAN.md); the design of the whole in [WEARABLES.md](WEARABLES.md).

Each feature has one section, kept up to date with the code:

```
## <Feature>

What the user sees: the behavior in a few sentences.
Rules: each rule with its constant and why (a source, or "our choice" with the reason).
Core: the libs/wearable API that implements it (file, class, function).
watchOS: the bridge and the Swift layer (files), what is platform specific.
Wear OS: what the port needs (the core call, the platform pieces to write).
Tests: the unit tests that pin the rules (file, test names).
Regression checks: the steps in the watch simulator and what must be seen.
History: the commits that changed the behavior, newest first.
```

The specs of the features done so far are written in step 0 of the plan.
