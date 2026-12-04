# Alpha 52 — native Acrylic repair

Alpha 52 follow-up: keep the SDK-generated DLL manifest's activation context active while loading and calling the self-contained Acrylic bridge. Do not silently substitute the shared runtime after a private DLL load failure. Add stage and runtime-path diagnostics; retain strict backend and parameter readback gates. The installed shared-runtime path still uses the official bootstrapper. Actual verification remains required.
