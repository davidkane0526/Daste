#pragma once
#include "../Services/SyncProgress.h"

namespace dk::sync {
// Deliberately static copy: a lock-screen notification cannot contain clip
// text, device identities, addresses, invitation codes or certificate pins.
struct SyncCopy {const wchar_t* title;const wchar_t* help;};
inline SyncCopy syncCopy(SyncState s,bool zh)noexcept{
 using S=SyncState;
 switch(s){
 case S::starting:return {zh?L"正在启动":L"Starting",zh?L"正在检查本机身份和历史库。":L"Checking this device and its history store."};
 case S::listening:return {zh?L"等待另一台电脑":L"Waiting for peer",zh?L"本机已监听。请在另一台电脑打开 Daste，启用该设备同步并确认两端的专网连接。":L"Listening. Open Daste on the other PC, enable this peer and check the private network on both PCs."};
 case S::connecting:return {zh?L"正在连接":L"Connecting",zh?L"请确认另一台电脑正在运行 Daste，且两端的 Tailscale 或局域网已连接。":L"Check that Daste is running on the other PC and both are on Tailscale or the same LAN."};
 case S::authenticating:case S::handshake:return {zh?L"安全验证未完成":L"Verification incomplete",zh?L"检查两台电脑的时间、Daste 版本和配对身份。确认无误后，在设备同步中重试。":L"Check both clocks, Daste versions and paired identities. Retry from Device sync after verifying them."};
 case S::unreachable:return {zh?L"未连通对端":L"Peer unreachable",zh?L"检查对端 Daste、Tailscale 或局域网、监听地址、端口及防火墙规则。":L"Check the other PC's Daste, Tailscale or LAN, listener address, port and firewall rules."};
 case S::bindFailed:return {zh?L"本机无法监听":L"Cannot listen",zh?L"检查本机专网地址和端口权限；确认端口未被占用。":L"Check the local private address, port permissions and whether the port is occupied."};
 case S::addressMissing:return {zh?L"监听地址不可用":L"Address unavailable",zh?L"恢复原 Tailscale 或局域网地址后重试；地址已改变时需更新配对。":L"Reconnect the original Tailscale or LAN address, then retry. Pair again if the address changed."};
 case S::portBusy:return {zh?L"监听端口被占用":L"Port in use",zh?L"关闭占用该端口的重复服务后重试。新邀请需要两个相邻的可用端口。":L"Close the conflicting listener and retry. New invitations need two adjacent free ports."};
 case S::trust:return {zh?L"无法确认设备授权":L"Trust not verified",zh?L"检查两端的已配对设备及本机存储。授权已撤销时不会自动重连。":L"Check trusted devices on both PCs and local storage. Revoked access is not restored automatically."};
 case S::certificate:return {zh?L"本机证书不可用":L"Certificate unavailable",zh?L"请使用配对时的 Windows 账户，检查系统时间、设备身份及证书。":L"Use the original Windows account and check the system clock, device identity and certificate."};
 case S::configuration:return {zh?L"连接配置不可用":L"Configuration unavailable",zh?L"在管理同步设备中检查授权、地址和端口，确认配置无冲突后恢复同步。":L"Open Manage sync devices. Check authorization, address and port conflicts before resuming."};
 case S::profile:return {zh?L"同步库与配置不匹配":L"Sync profile unavailable",zh?L"请打开配对时使用的历史库和同步库。为防止错发，未切换到其他库。":L"Open the history and sync stores used when pairing. No other profile was substituted."};
 case S::captureUnavailable:return {zh?L"监听未就绪":L"Capture unavailable",zh?L"检查本机剪贴板监听状态和使用中的配置，再从管理同步设备恢复。":L"Check the local listener and active profile, then resume in Manage sync devices."};
 case S::storage:return {zh?L"本机存储异常":L"Local storage error",zh?L"检查磁盘空间、数据库权限或占用情况，再重试。请勿删除历史库。":L"Check free space, database access and locks, then retry. Do not delete your history."};
 case S::stopped:return {zh?L"同步已暂停":L"Sync paused",zh?L"在管理同步设备中按需恢复。":L"Resume the intended peer in Manage sync devices."};
 case S::connectedOnly:return {zh?L"仅连接测试":L"Connection only",zh?L"连接正常，但本次未授权自动传输。":L"Connected. Automatic transfer was not authorized for this session."};
 case S::queueOnly:return {zh?L"只入队，不发送":L"Queue only",zh?L"当前仅收集允许的复制记录，未启用自动传输。":L"This session queues eligible copies but does not send them."};
 case S::capturePaused:return {zh?L"剪贴板记录已暂停":L"Capture paused",zh?L"连接仍在。请从托盘恢复剪贴板记录，再复制一段新文本。":L"Still connected. Resume clipboard capture in the tray and copy new text."};
 case S::waitingForCopy:return {zh?L"已连接，等待新复制":L"Connected, waiting for copy",zh?L"不会自动补发旧历史。请从允许的应用复制一段新文本，到另一台电脑的历史中查看。":L"Old history is not sent. Copy new text in an allowed app, then check history on the other PC."};
 case S::filtered:return {zh?L"刚才的复制未入队":L"Copy not queued",zh?L"在同步状态中查看捕获原因，例如隐私标记、应用排除或不支持的格式。":L"See capture diagnostics in Sync status for exclusions, privacy flags or unsupported formats."};
 case S::pending:return {zh?L"等待对端保存":L"Delivery pending",zh?L"队列仍有待确认条目。保持两端运行，检查对端历史库是否可写。":L"Items are awaiting confirmation. Keep both apps running and check the other history store is writable."};
 case S::sourceChanged:return {zh?L"来源已变更或不可用":L"Source unavailable",zh?L"请在允许的应用中重新复制原内容。":L"Copy the original content again in an allowed app."};
 case S::queueRejected:return {zh?L"无法加入同步队列":L"Queue rejected",zh?L"检查设备授权和队列容量，先等待积压条目传完再重新复制。":L"Check trust and queue capacity. Let pending items drain before copying again."};
 case S::unsupported:return {zh?L"格式未获支持":L"Unsupported format",zh?L"请先复制纯文本，并确认两端配对时授权的格式一致。":L"Try plain text and check both peers agreed to the same formats."};
 case S::quarantined:return {zh?L"对端尚未确认保存":L"Not committed yet",zh?L"检查对端存储和历史库。已隔离的记录不算传输成功。":L"Check storage on the other PC. Quarantine is not a final delivery receipt."};
 case S::firstSent:return {zh?L"首次发送已确认":L"First send confirmed",zh?L"对端已确认写入历史。是否写入系统剪贴板由对端单独设置。":L"The peer confirmed a history save. Writing to its system clipboard is a separate option."};
 case S::firstReceived:return {zh?L"首次接收已保存":L"First item received",zh?L"已写入本机历史。自动写入系统剪贴板需要单独开启。":L"Saved to local history. Applying received items to the system clipboard is a separate option."};
 case S::firstBoth:case S::transferred:return {zh?L"已确认传输":L"Transfer confirmed",zh?L"本次连接已有条目写入历史。收发计数见同步状态与队列。":L"History delivery confirmed. See Sync status and queue for session counts."};
 case S::saveFailed:return {zh?L"同步设置未保存":L"Sync settings not saved",zh?L"请检查历史库是否可写。重启后可能沿用旧配置，请在重启前重新确认“启动时自动连接”。":L"Check history write access. Old settings may apply after restart. Verify Reconnect on startup before restarting."};
 case S::inviteExpired:return {zh?L"邀请已过期":L"Invitation expired",zh?L"请在原电脑创建新邀请，并保持 Daste 运行。":L"Create a fresh invitation on the original PC and keep Daste running."};
 case S::inviteFailed:return {zh?L"未完成配对":L"Pairing incomplete",zh?L"检查邀请是否有效以及两台电脑的专网连接。在添加设备中重试。":L"Check the invitation and private network on both PCs, then retry from Add device."};
 default:return {zh?L"同步未开启":L"Sync off",zh?L"添加设备，或在管理同步设备中选择需要恢复的电脑。":L"Add a device or resume a particular peer in Manage sync devices."};
 }
}
}
