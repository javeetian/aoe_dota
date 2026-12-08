# 局域网房间、重连和重赛

直接启动 Windows 程序进入主菜单。点 **Host LAN room** 开五人房，把房主电脑的局域网 IPv4 或主机名及 UDP 端口（默认 7777）发给队友。**Join by address** 分别填写地址和端口。**Solo training** 使用快速对局配置。显示预设和垂直同步选项保存在本机。

选择独占军事席位后准备；五个席位是兵营、靶场、马厩、攻城工坊和城堡。兵营席位同时拥有剑士和枪兵，进对局后在兵营里按 `T` / `Y` 选择训练，不再在大厅二选一。键盘 `1`–`5` 和 `Enter` 也能操作。配置人数都入座、准备后开局。俯视按 `Esc` 打开本地菜单，不暂停服务器。胜利或失败后，房主点 **Return everyone to room** 或按 `Enter`：连接和玩家身份保留，席位与准备状态清空，下一局用新的场景、任务、时钟和实体 ID。

断线后，只要原房主还在，主菜单点 **Reconnect to last room**（或点超时提示文案）接回原席位与单位。主菜单不放 **Forget saved seat**，避免误触清掉凭证；需要丢弃旧凭证时在 **Join by address** 页使用 Forget。已受理的任务在断线期间继续执行。客户端只在本次运行中记住最近一局的凭证；重启程序后无法认领。房间里离线席位仍占名额，房主可主动清掉预留；结算回房时也会释放仍离线的席位。房主退出会解散房间，不迁移主机。

凭证由 Windows 主机用系统随机数发生器生成，登录后用所属控制器的可靠 RPC 交换。每个连接只有一次提交机会且有限时。服务端只按自己的离线席位记录认领，不接收客户端自报玩家 ID。凭证不放进 URL、公开快照或磁盘；局域网传输未加密。

## 开发启动与测试

下面的地图和连接命令行用于开发环境；Windows Shipping 试玩包从菜单开房和加入。

- 命令行显式传 `/Engine/Maps/Entry` 可跳过主菜单，直接进入单人房。
- 房主传 `/Engine/Maps/Entry?EmpirePlayers=2?listen` 开两人开发房，或用 [Prototype.ps1](../Scripts/Prototype.ps1)。五人房可加 `?EmpireScenario=Rapid` 走快速对局。客户端传 `127.0.0.1:7777` 或 `unreal://hostname:7777`；房主用 `-port=<port>` 指定监听端口。
- 无需额外地图资产：原生主菜单复用 `Entry`，只在进入房间时生成战场。
- `EmpireDota.Editor.RoomLoopback` 用监听主机与本机真实客户端走重连和重赛：客机在采集被接受后广播 `ConnectionTimeout`，回到主菜单再调用 **Reconnect to last room**，认领原席位与离线交付。要单独运行，用 `UnrealEditor-Cmd.exe` 的 `-ExecCmds="Automation RunTests EmpireDota.Editor.RoomLoopback" -TestExit="Automation Test Queue Empty"`。纯规则 `room_rejoin_and_rematch` 检查离线施工和训练、预留、席位重置和 ID 连续性。
- 本机复现「传输层丢包」可用 [LoopbackRelay.py](../Scripts/LoopbackRelay.py)：客户端连中继端口，中继再转发到房主端口；创建暂停文件后双向丢包，可得到真实 `ConnectionTimeout` 与主菜单重连入口，而无需改 Windows 防火墙。
