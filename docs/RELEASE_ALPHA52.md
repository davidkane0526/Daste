# Alpha 52 — native Acrylic repair

Alpha 52 follow-up: keep the SDK-generated DLL manifest's activation context active while loading and calling the self-contained Acrylic bridge. Do not silently substitute the shared runtime after a private DLL load failure. Add stage and runtime-path diagnostics; retain strict backend and parameter readback gates. The installed shared-runtime path still uses the official bootstrapper. Actual verification remains required.

Follow-up for stage 4 HRESULT 0x8007007E: register the private SDK directory with the Windows loader for process lifetime before bridge initialization, including delayed WinRT class-server dependencies. Use the restricted default DLL search policy rather than PATH/current-directory changes. The strict native controller gate remains mandatory; shared-runtime installation and visual fidelity still require verification.

Follow-up for 0x80070057: explicitly initialize WinRT STA before loading the bridge, bootstrap shared SDK before resolving bridge dependencies, separate raw WinRT factory status from the capability-method status, and attempt actual controller creation if only the optional capability query throws. Native controller SetTarget and exact 12/65 opacity readback remain mandatory. The build tests private and shared SDK paths independently and does not publish on either failure. No package layout changes.
