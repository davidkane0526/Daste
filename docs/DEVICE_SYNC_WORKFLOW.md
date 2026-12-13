# Device sync after Alpha 189

One public settings category, Device sync, contains Add device, device name, trusted devices, automatic sync, receive-to-clipboard, status and advanced settings. Pairing preparation and diagnostics are nested under Advanced sync settings.

Create a private one-use invitation on one PC; Daste prefers Tailscale IPv4 and uses the saved default port. Keep the inviter running until the other PC joins. On the second PC choose Join invitation and paste the code. Each side explicitly confirms the trusted-device scope and startup reconnection in one authorization. The default for a new profile is all identified applications, excluding privacy-marked/uncertain sources, built-in blocked owners and user exclusions. Existing explicit allowlists are not silently widened. The app scope may be changed in advanced settings and explicitly applied to an existing trusted peer. Pausing or restarting a peer retains trust and history; revocation clears saved configuration.

Automatic transfer supports text and negotiated supported PNG/DIB images; existing manual rich-text transfer is unchanged. Automatic HTML/RTF, arbitrary clipboard formats and actual cross-network hardware acceptance are not implied by this change. Image mode is negotiated on both sides, so changing the default in advanced settings affects new invitations only. The invitation expires in seven days and the listener must remain online; no new firewall permissions are granted automatically.


Follow-up: new invitation allocation reserves adjacent port pairs for remembered/active listeners. Successful enrollment saves the peer configuration before the runtime worker starts so a temporary failure can be retried. Closing the invitation display keeps the invitation active; the separate Cancel invitation command revokes it. Browser/Office text containing HTML or RTF companions now projects only Unicode into the automatic text channel, preserving all local formats and the existing wire protocol. Automatic rich formatting itself remains unsupported; use manual rich transfer when necessary.


## Opt-in passive rich text mode
Advanced settings offers Text only, Text and images, and Text, images and passive rich text for new invitations. Existing devices keep their old consent and LIVE/2 or LIVE/3 protocol. The new mode uses LIVE/4 and an enrollment prefix that binds the rich capability; both devices must use a compatible version and pair in this mode. Captures project safe HTML/RTF companions with Unicode, retaining plain text for old peers or unsafe/unsupported companions. File drops, embedded objects, active markup, unknown formats and privacy-excluded sources remain disallowed. The full original local clipboard is never changed. No promise of arbitrary Office rich formatting or old-client compatibility in LIVE/4.

## Ordering with multiple peers
Workers share one local capture queue. One worker at a time reads the next committed snapshot and queues it for its authorized recipients. Other workers can keep servicing their connections. Clearing the queue during a read invalidates that snapshot. The portable `core_platform_boundary` test delays the first read while another worker pumps the same queue. It checks local enqueue order, not remote delivery order or physical two-PC acceptance.

Within one peer's automatic outbox, eligible captures are claimed by origin sequence. An older image still in backoff does not hold up new text; once due, its retry precedes newer eligible captures. Manual transfers keep their existing priority. This is not strict delivery order across outages.
