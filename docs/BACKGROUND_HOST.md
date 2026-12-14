# Background host checks

## Launch and login

* Windows keeps one per-user Daste Run entry. By default its command is the
  quoted executable. An explicitly enabled custom profile adds a quoted
  `--profile-dir` path; no other process flags are copied. If a different
  startup entry exists, the trial cannot replace or remove it. Use the
  original profile to change that entry first. A debug, CI, isolated-peer or
  no-consent session cannot change the Run entry. Commands over the Windows
  260-character limit are not registered.
* A second launch cannot join the existing capture session. It exits with
  code 1 after a non-waiting current-session Windows notice. If notification
  is unavailable, a sound is requested and `launch_notice_failed` is logged.
  A rejected second launch logs `launch_blocked_by_host`, not a crash. This
  does not change detection of competing legacy hosts. An older executable
  with a blocking warning may still be misidentified by the incumbent.
* Closing the history panel hides it. Tray Exit requests an orderly shutdown.
  The separate hidden application owner handles the updater's close request.
  An unexpected `confirmed_competing_host` is a logical stop, not evidence of
  an unhandled exception. Check the source commit and matching symbols before
  attributing a crash; do not share raw dumps, clipboard contents or profiles.
