# Native settings migration — phase 1

Normal tray and command-line Options now route to the existing Daste settings center. The History page supports exact retention values, application include/exclude filters, and reset of application filters. Database management can select an existing compatible database, with explicit confirmation and automatic retention disabled, without opening the legacy property sheet. Existing merge and protected import paths are retained.

Compatibility entry: History > Application capture rules > Legacy advanced settings. Unmigrated options (supported formats, secondary shortcuts, copy buffers, quick paste, friends/network, statistics/about, other advanced settings) still use the old sheet through this explicit entry. The legacy diagnostic launch flag also remains. Next phases migrate these before removing the entry. No database schema change. Native UI regression test now checks a Chinese retention dialog without opening the legacy sheet.
