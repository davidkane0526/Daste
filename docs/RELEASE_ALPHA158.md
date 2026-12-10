# Daste Alpha 158

Alpha 158 extracts the native-trial capture lifecycle into a platform-neutral controller and moves Windows wide-path conversion to the MFC/Win32 adapter boundary. The portable core compiles the session contract. Added deterministic lifecycle tests for legacy-capture exclusion, invalid/failed sessions, duplicate start, unexpected capture stop and shutdown/retry.

This does not switch the default backend, remove Ditto/MFC, or ship a standalone native shell. Physical two-PC acceptance remains separate. See docs/ALPHA158_HOST_DECOUPLING.md.
