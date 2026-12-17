# iPhone 与 Windows 剪贴板同步

Daste 原生版可通过 HTTPS 与一台配对手机同步纯文本。Windows 端在允许的应用完成本地捕获后更新待发送文本。iPhone 在快捷指令运行时发送或接收，由用户选择 App 打开和关闭触发条件。手机写入 Windows 系统剪贴板后可直接 `Ctrl+V`。Windows 发来的文字在 iPhone 快捷指令写入剪贴板后可直接粘贴。

首版支持单台手机、纯文本和内存中的最新一条待传内容。iPhone 端可能要求允许网络或读取剪贴板，自动化执行还取决于当前 iOS 版本及锁屏状态。CopiaGo 的全局监听采用 USB 信任配对和 Apple 开发者服务。Daste 这里采用快捷指令的 App 事件，不需要 USB 配对或开发者模式。

## Windows 配对与启动

1. 选择同一私有网络内可以从 iPhone 访问的 PC 地址。建议为 PC 保留固定 IPv4 地址。配置能被 iPhone 信任且 SAN 与该地址匹配的 HTTPS 服务器证书。已有服务器证书可直接使用。若需要生成局域网证书，可按下文操作。
2. 从托盘退出 Daste，以普通 Windows 用户身份运行 `Daste.exe --mobile-pair`。电脑会生成并显示一个随机密钥。将整个密钥填进自己手机上的快捷指令。配对命令每次运行都会轮换密钥，因此重配后更新手机上所有相关请求的请求头。Daste 将密钥以当前用户的 DPAPI 加密保存到 `%LOCALAPPDATA%\Daste\MobileSync.key`。
3. 从 Daste 目录运行下面的命令。将地址替换成实际地址。`--mobile-allow` 是 Windows 发送端专用的可执行文件名白名单，默认 `notepad.exe`。多个应用以分号分隔。

```powershell
.\Daste.exe --mobile-sync '192.168.1.20:8443' --mobile-allow 'notepad.exe;explorer.exe'
```

手机收到的是启动后符合规则的纯文本复制。Windows 捕获暂停或已被本地规则排除的内容不会发布。手机发来的文本带有剪贴板忽略标记，可直接粘贴，不写入 Daste 历史，也不经 Daste 转发给其他设备。退出 Daste 即关闭接口。正常启动时省略 `--mobile-sync` 即可停用该功能。

### 配置局域网 HTTPS

以下 PowerShell 命令在管理员窗口执行。用 PC 的实际私有 IPv4 地址替换示例值，用平时运行 Daste 的 Windows 用户替换 `$dasteUser`。单独记下 CA 和服务器证书的指纹以便撤销。已有受信任证书时，使用该证书指纹完成 HTTPS 绑定并跳过证书生成步骤。

```powershell
$dasteAddress = '192.168.1.20'
$dastePort = 8443
$dasteUser = 'MY-PC\my-user'
$dasteEndpoint = "${dasteAddress}:$dastePort"
$dasteAppId = '{52de13d3-091d-4489-90c7-dd465b377741}'

$dasteCa = New-SelfSignedCertificate -Type Custom -Subject 'CN=Daste Mobile LAN CA' `
    -CertStoreLocation Cert:\LocalMachine\My -KeyAlgorithm RSA -KeyLength 3072 `
    -HashAlgorithm SHA256 -KeyExportPolicy NonExportable -KeyUsage CertSign,CRLSign `
    -TextExtension @('2.5.29.19={critical}{text}CA=1&pathlength=0') `
    -NotAfter (Get-Date).AddYears(2)
$dasteLeaf = New-SelfSignedCertificate -Type Custom -Subject "CN=$dasteAddress" `
    -Signer $dasteCa -CertStoreLocation Cert:\LocalMachine\My -KeyAlgorithm RSA `
    -KeyLength 2048 -KeyExportPolicy NonExportable -HashAlgorithm SHA256 `
    -KeyUsage DigitalSignature,KeyEncipherment -NotAfter (Get-Date).AddMonths(6) `
    -TextExtension @("2.5.29.17={text}IPAddress=$dasteAddress", '2.5.29.37={text}1.3.6.1.5.5.7.3.1')
Export-Certificate -Cert $dasteCa -FilePath .\Daste-Mobile-CA.cer

netsh http add sslcert "ipport=$dasteEndpoint" "certhash=$($dasteLeaf.Thumbprint)" "appid=$dasteAppId" certstorename=MY disablelegacytls=enable
netsh http add urlacl "url=https://$dasteEndpoint/daste-mobile/" "user=$dasteUser"
New-NetFirewallRule -DisplayName 'Daste Mobile Clipboard' -Direction Inbound `
    -Action Allow -Protocol TCP -LocalPort $dastePort -LocalAddress $dasteAddress `
    -RemoteAddress LocalSubnet -Profile Private
```

将导出的 `Daste-Mobile-CA.cer` 公共证书通过可信途径交给 iPhone。安装描述文件后，在「设置 → 通用 → 关于本机 → 证书信任设置」中打开该 CA 的完全信任。快捷指令 URL 中使用证书上的地址。使用私有网络防火墙范围，避免在路由器上配置公网转发。HTTPS 启动失败时，用 `netsh http show urlacl` 和 `netsh http show sslcert` 检查绑定及用户权限。[Microsoft HTTP.sys 配置](https://learn.microsoft.com/en-us/windows-server/administration/windows-commands/netsh-http) [Apple 证书信任设置](https://support.apple.com/en-us/102390)

停用并撤销时，退出 Daste、关闭手机上的自动化，然后删除这条 URL 保留和 SSL 绑定、移除对应防火墙规则及专用证书，并在 iPhone 移除该 CA 的描述文件。换手机时，退出 Daste 后运行 `--mobile-pair` 即可作废旧密钥。

## iPhone 快捷指令

先手动运行两个快捷指令各一次，确认文字和权限，再在「自动化」中启用。以下所有「获取 URL 内容」动作都加上 `Authorization` 请求头，值为 `Bearer <完整配对密钥>`，`Bearer` 后有一个空格。地址以 `https://192.168.1.20:8443/daste-mobile/v1` 为例。含密钥的快捷指令仅留在自己控制的设备上。[Apple 手册中的 HTTP 请求动作](https://support.apple.com/guide/shortcuts/request-your-first-api-apd58d46713f/ios)

**Windows → iPhone**

1. `GET /pull`。用「从输入中获取词典」读取返回值，再读取 `id`。如果 `id` 为空，结束。
2. 取同一个词典的 `base64`，用「Base64 编码」动作切换到「解码」，再用「从输入中获取文本」获取解码后的文本。
3. 使用「拷贝到剪贴板」，展开选项并启用「仅本机」。然后 `POST /ack`，附加请求头 `X-Daste-Clip`，值为步骤 1 的 `id`。请求体选「JSON」并保留为空词典。
4. 自动化选择「App → 打开时 → 立即运行」，执行这条快捷指令。选择需要粘贴的 App，避免选中「快捷指令」本身。

**iPhone → Windows**

1. 用「获取剪贴板」取得内容。只在剪贴板类型为文本且有内容时继续。手动快捷指令也可以从分享菜单接收文本作为输入。
2. 对文本执行「Base64 编码」，关闭换行，把结果留作请求体。另取一个「随机数」，将随机数和当前日期组成文本，再使用「生成哈希」计算 SHA-256。哈希作为本次操作的事件 ID，重试相同操作时沿用该 ID。
3. `POST /push`，附加 `X-Daste-Event` 请求头，值为事件 ID。请求体选「文件」，变量选步骤 2 的 Base64 结果。必要时先用「设定名称」将该变量指定为 `clip.txt` 再传入。Windows 返回 `200` 后，在 Windows 应用中测试粘贴。
4. 要启用自动发送，为一个专门处理可同步文字的 App 建立「关闭时」自动化。在该 App 的「打开时」流程末尾（收取 PC 文本后）读取当前剪贴板，对文本取 SHA-256，并将摘要覆盖保存到「我的 iPhone」内预先选定的文件。关闭时先比较当前文本摘要和这份摘要。有打开时记录且摘要发生变化才执行发送。这样可跳过打开 App 时已存在的剪贴板内容。首次验证通过后，将触发方式设为「立即运行」。无法安全划定来源时，可从分享菜单手动发送。

iOS 的 App 事件本身不携带剪贴板来源，也无法代替系统剪贴板变动监听。自动发送仅适用于你明确选择的 App，避免把密码管理器、验证码或其他敏感 App 设为触发来源。[Apple App 自动化触发条件](https://support.apple.com/guide/shortcuts/setting-triggers-apde31e9638b/ios) [Apple 剪贴板动作](https://support.apple.com/guide/shortcuts/apd081d9d61f/ios)

## 验收

- 用记事本复制中文、换行和表情。在 iPhone 打开目标 App，验证粘贴结果和 ACK 后再次打开时剪贴板不被覆盖。
- 从 iPhone 发送一条不同的纯文本。在 Windows 验证直接粘贴、没有入历史、没有再次从 `/pull` 返回。重复提交同一事件 ID，确认 Windows 不会再次覆盖剪贴板。
- 用空剪贴板、图片、未列入 Windows 白名单的 App 和带排除标记的内容验证过滤。确认受 Daste 文本规则排除的内容不会发布。
- 确认配对密钥缺失、错误或轮换后，旧授权请求失败。断网期间复制多条 Windows 文本，恢复网络后最多收到最近的一条，超过十分钟的待发送内容不会再返回。
- 验证自动化在锁屏、App 快速切换和系统弹出粘贴授权时的实际表现。iPhone 物理机验收目前为 **NOT RUN**。

## Android 调研

Android 10 及以后，读取系统剪贴板通常要求 App 在前台获得焦点或成为默认输入法。Daste 若做独立 Android 客户端，可先做分享菜单发送和前台收取，再把输入法作为用户单独启用的自动途径。现成方案中，Microsoft 手机连接支持部分 Android 机型的跨设备复制粘贴，SwiftKey 则可通过微软账号与 Windows 同步文字。这些是独立方案，当前 Daste 只实现了 Windows 端与快捷指令的接口。[Android 剪贴板访问限制](https://developer.android.com/about/versions/10/privacy/changes#clipboard-data) [Microsoft 手机连接](https://support.microsoft.com/en-gb/windows/apps/phonelink/seamlessly-transfer-content-between-your-devices) [SwiftKey 云剪贴板](https://support.microsoft.com/en-us/swiftkey-keyboard/how-to-use-microsoft-swiftkey-keyboard-to-copy-and-paste-text-between-swiftkey-and-windows)

与 CopiaGo 的调试通道思路最接近的是 scrcpy。经用户授权连接后，scrcpy 会将 Android 的剪贴板变化同步给电脑。反向传输在 scrcpy 会话中向手机执行粘贴时触发。Android 11 起可以使用系统的无线调试配对。[scrcpy 剪贴板行为](https://github.com/Genymobile/scrcpy/blob/master/doc/control.md#copy-paste) [scrcpy 连接方式](https://github.com/Genymobile/scrcpy/blob/master/doc/connection.md#tcpip-wireless)
