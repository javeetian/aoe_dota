# Windows 构建与交付

试玩者使用整个 Win64 `Archive` 目录，或解压附带的 ZIP 后双击 `EmpireDota.exe`。不要只拷贝启动器；旁边的 `Engine`、`EmpireDota` 数据和运行库都要留在原处。不需要 Unreal Editor。首次启动如缺少 VC++ 运行库，可运行包内的 `Engine\Extras\Redist\en-us\vc_redist.x64.exe`。

菜单里可选单人训练、开五人局域网房、按地址加入。所有人使用同一份包。加入方填写房主的局域网 IPv4 或主机名，默认 UDP 7777。首次开房若有 Windows 防火墙提示，由房主按所在网络的策略放行；可信家庭或办公局域网可只允许专用网络。单人训练无需放行。玩法和席位见 [GameDesign](GameDesign.md)，重连及重赛见 [Room](Room.md)。

## 开发者复现

在仓库根目录用 Windows PowerShell 5.1 和已安装的 UE 5.8 执行：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\Scripts\Prototype.ps1 Test
powershell -NoProfile -ExecutionPolicy Bypass -File .\Scripts\Package.ps1 -Configuration Development
powershell -NoProfile -ExecutionPolicy Bypass -File .\Scripts\PackagedSmoke.ps1 -Archive '<上一步打印的 Archive 路径>'
powershell -NoProfile -ExecutionPolicy Bypass -File .\Scripts\Package.ps1 -Configuration Shipping -Zip
```

可显式加 `-EngineRoot` 或设 `UE_ROOT`。`Package` 调用 UE 的 `BuildCookRun` 编译、烘焙 `/Engine/Maps/Entry`、分阶段暂存、生成 PAK 和 IoStore 并归档。烘焙产物写本地文件，不依赖 Zen 暂存服务；这不关闭引擎的 Zen 派生数据缓存。每次输出在独立的 `.build/packages/Win64/<配置>/<运行 ID>/`；`Package.json` 记录引擎版本、Git 起点和工作树状态、文件位置、容器体积、可执行文件及可选 ZIP 的 SHA-256。UAT 与编译日志留在同级 `UAT`，不混入分发包。

`PackagedSmoke` 启动两对真实 Development EXE，每对为一个监听主机与一个本机客户端。胜利局由客机采集、交货、建造、训练并打掉敌方主基地，两端核对战报；失败局等待真实 AI 波次攻下己方主基地。两端都看到目标零血和胜败后，房主用正常接口回同一房间，验证身份保留、战场重建和统计清零。报告位于 `.build/packaged-smoke/`。脚本只清理自己启动的进程；脚本驱动和加速对局只存在于 Development 打包测试。

## 双步兵发行包（本机验证，跨机/真人待验）

- 当前 Shipping ZIP：`.build/packages/Win64/Shipping/20261208T161832Z-1dd1b045/EmpireDota-Win64-Shipping.zip`（261,921,412 字节），构建自干净提交 `f13249c`，UE 5.8.4；SHA-256 `3969ACBD3A6F6170F8EF912C08607DCECFE9A3B4E932F54DA691D246491EB95F`。
- Development 包 `20261208T161526Z-c87bfb84` 同为 `f13249c`；`PackagedSmoke` 用两对真实 Development EXE 通过 Victory 和 Defeat，回房重赛正常。日志：`.build/packaged-smoke/20261208T161649Z-34ebf41c/`。
- 新 Shipping 包五进程菜单局：`5/5 connected`，P1 Infantry / P2 Archer / P3 Knight / P4 Ram / P5 Guard，`00:18` 开局。P2 在 `00:21` 主动离房，房主 `00:27` 显示 `4/5`、P2 Archer (offline)，对局继续；Front 仅 Reconnect，`01:39` 认领回 `5/5` 和 P2 Archer，其余席位未中断。证据：`.build/shipping-room/dual-infantry-1dd1b045-20261209T004501/`。
- 同一 Shipping 包另用五个图形进程开正式局，弓兵、骑士、冲车席位的农民分别交木材、食物、金矿。房主实建兵营，`01:59` 同时训练剑士和枪兵，客机也显示两项训练并行，`02:15` 房主看到两兵均已出场，`04:11` 见两项军事科技均已完成。骑士客机进出农民第一人称而采集任务继续；近卫客机第一人称移动农民，房主俯视见位置同步；弓兵客机能定位近卫的集结标记。证据：`.build/shipping-room/dual-infantry-1dd1b045-rematch-20261214/`。
- 新 ZIP 按试玩者路径解压到干净目录后，根目录 `EmpireDota.exe` 可启动；Solo training 大厅显示单个 Barracks 角色（Swordsman + Spearman），进入石脊关后为 `P1 Infantry`；`F` + 右键木材使共享木材 `50→60`、教学推进到 `2/4`。证据：`.build/zip-smoke/dual-infantry-1dd1b045-20261209T005159/`。
- 编辑器 Development 图形窗口完成双步兵冒烟：建造 Barracks 后 `T` 训练剑士、`Y` 训练枪兵，两个训练位同时进行（队伍面板 `2 train`，选中详情同时显示 `Training Swordsman` / `Training Spearman`），首个免费、第二个扣 40F/20W；`U` / `I` 分别显示两项步兵科技。证据：`.build/gui-smoke/20261209T001500/`。
- 纯规则 12/12、UE 自动化 5/5 通过；报告 `.build/ue-tests/583e1c5aa0fb4b8f8d90a5d5ca45664a/index.json`。
- 仍未完成：跨机、物理断网、五位真人。本机证据不替代这些。

## v0.1.0 本机交付记录

> **历史说明：** 下面 `8d7970d0` 记录属于旧的“兵营剑士/枪兵二选一”规则；双步兵验证见上一节，旧包保留为历史。

- 上一份（旧的二选一规则）发行包：`.build/packages/Win64/Shipping/20261207T152821Z-8d7970d0/EmpireDota-Win64-Shipping.zip`（261922612 字节）。构建自干净提交 `4365a0a`，UE 5.8.4。ZIP 的 SHA-256：`316DA335D626F4BA0ECA7BF3C9D565126933B9D74EAC3C76B30CF55083D66A5A`。含传输超时后菜单可重连，以及 Front 页仅保留 **Reconnect**（Forget 挪到 Join 页）的命中修正。上一份 `20261206T164151Z-51acd556`（提交 `27384a5`，SHA-256 `FAF54C813D80E0C541EA76171229CF4D7BE46D7620ACCC81A0339AF1EF069BDA`）仍是菜单开房+加入与多数 Shipping 走局证据；更早的 `20261206T142401Z-bb354b72`（提交 `368ab29`）仍是五席画面局证据。
- `51acd556` Shipping 包已用菜单复验两人房：房主从主菜单开五人房（进程监听 `127.0.0.1:47777`），客机主菜单 **Join by address** 填 `127.0.0.1` / `47777` 后 Enter 连接；两端大厅均为 `2/5 connected`，房主为 P1、客机为 P2。证据：`.build/shipping-room/menu-verify-20261207T214544/`（`both-2of5-lobby.webp`、`NOTES.txt`、UDP 摘录）。未在该包上重跑完整五席画面局。
- 当前 `8d7970d0` Shipping 包已用主菜单开房+经 `LoopbackRelay` 的 Join（`127.0.0.1:47778`）进到 `2/5`；暂停中继约 60 秒后 Front 仅 **Reconnect**（无 Forget），点 Reconnect 认领回 `2/5` / P2。证据：`.build/shipping-room/transport-udp-shipping-reconnect-20261207T153500/`（`client-timeout-ok.png`、`host-reclaim-ok.png`、`NOTES.txt`）。
- 同一 `8d7970d0` 包另用五个图形进程主菜单开房+Join（`127.0.0.1:47777`）进到大厅 `5/5 connected`，五席选角并全部 Ready 后进入正式石脊关（队面板 `5 of 5 connected`，枪兵/冲车/骑士/弓兵/近卫）。证据：`.build/shipping-room/five-seat-ready-20261207T160600/`（`host-5of5.png`、`host-matchstart.png`、`C2-matchstart.png`、`NOTES.txt`）；入房截图另见 `five-seat-8d7970d0-20261207T154500/`。
- 同一 `8d7970d0` 五席正式局闲置不出兵：对局钟 `05:26` 己方主基地被 AI 攻破，五端失败战报列出 P1 Spearman / P2 Ram / P3 Knight / P4 Archer / P5 Guard；房主 **Return everyone to room** 后大厅为 `Stonepass LAN / Round 2`、`5/5 connected / 0/5 ready`，席位保留、准备清空。证据：`.build/shipping-room/five-seat-defeat-20261207T161500/`（`host-inmatch.png`、`host-defeat.png`、`Host-round2.png`、`C2-round2.png`、`NOTES.txt`）。这不是真人用时样本，也未做跨机或物理断网。
- 同一 `8d7970d0` 包的五席菜单正式局中，P2 在 `00:22` 左右让农民采集木材，`00:27` 主动离房。房主在 `00:34` 显示 `4/5`、P2 Ram (offline) `Hauling 10 Wood`，共享木材 `70`；离线 60 秒内木材继续到 `210`，对局全程未停。客机 Front 仅显示 **Reconnect to last room**；认领后房主在 `01:47` 回到 `5/5`、木材 `240`，C2 恢复 P2 Ram (you) 且农民仍 `Gathering`，`02:07` 木材 `290`，其余四席未中断。证据：`.build/shipping-room/five-seat-reconnect-8d7970d0-20261208T221937/`（`C2-harvest-order.png`、`host-4of5-reserved.png`、`host-stock-60s-away.png`、`host-5of5-reclaimed.png`、`C2-match-reclaimed.png`、`host-stock-after-reclaim.png`、`C5-match-after-reclaim.png`、`NOTES.txt`）。这不是跨机或物理断网证据。
- 当前 `8d7970d0` ZIP 已按试玩者路径复验：`Get-FileHash` 为记录的 SHA-256；用 7-Zip 解压到干净目录后运行根目录 `EmpireDota.exe`（不依赖 UE），从主菜单进入 Solo training、选剑士开局，`F` + 右键木材后共享木材 `50→60`、教学推进到 `2/4`。证据：`.build/zip-smoke/20261208T222804/`（`front.png`、`lobby.png`、`match.png`、`harvest.png`、`NOTES.txt`）。这不是跨机证据。
- Windows 10 19044 上直接运行根目录 Shipping EXE（无启动参数），从主菜单进入石脊关。手动完成采集、造兵、拆前哨和敌方主基地，`02:02` 胜利，战报显示首兵 `01:17`、交付 140 木材，按 Enter 回到第 2 局。滚轮切入第一人称、Esc 恢复俯视均正常。随后从主菜单建立五人房，确认该进程监听默认 UDP 7777。
- 同一 Shipping 包另用五个独立图形进程联机：房主带 `-multihome=127.0.0.1 -port=47777` 从菜单开房，其余四端从菜单按 `127.0.0.1:47777` 加入。枪兵、弓兵、骑士、冲车、近卫五席全部准备后进入正式石脊关；五端看见相同库存和开局时钟。近卫客户端主动离房期间，原农民仍在交木材（共享木材由 80 增到 90）；同一进程重新认领 P5 和原农民任务，其余四端未中断。
- 这场五端回环测试不出兵防守。五端同步显示首波预警和基地遇袭，`05:26` 己方主基地被 AI 攻破，五端都显示失败。房主让全队回到原房，保留 P1–P5 并清空准备状态；换剑士重新准备后五端进入第 2 局，时钟、库存和农民任务恢复初始状态。这不是正式局的真人用时样本，也未更改防火墙或测试物理断网。截图：`.build/shipping-room/20261206T143305Z/` 中的 `five-seat-raid-warning.png`、`five-seat-defeat.png` 和 `five-seat-round-two.png`。
- Development 独立进程日志：`.build/packaged-smoke/20261206T142224Z-af79d0ec/`。快速局客机在 `01:09` 击破敌方主基地；闲置局 AI 在 `02:43` 击破己方主基地。两局的房主和客机均验证目标零血及胜败，回同一房间后保留身份、重置战场与统计。时间为对局钟，不是正式局的节奏样本。
- 本机用 `Scripts/LoopbackRelay.py` 把客户端接到 `127.0.0.1:47778`，再经中继到两人 Development 房主 `47777`；创建暂停文件后双向丢包。客户端在约 60 秒后出现真实 `ConnectionTimeout`，回到主菜单并显示「Connection to the host was lost…」与 **Reconnect to last room**；房主仍保留空出席位。证据：`.build/shipping-room/transport-udp-20261206T154200Z/`。这不是物理拔线或跨机断网。
- Development 包 `20261207T150901Z-11b56440` 复跑同一中继路径：超时后 Front 仅 **Reconnect**；点 Reconnect 经 `127.0.0.1:47778` 认领回 `2/5`，客机仍为 P2。证据：`.build/shipping-room/transport-udp-dev-reconnect-20261207T151000/`。同一修正已打进并在 Shipping `8d7970d0` 上用菜单复验（见上条）。
- 最终游戏源版本通过 10 项纯规则测试和 6 项 UE 自动化，包括两种五席阵容、双视角和断线认领。报告：`.build/ue-tests/dd9606b36f7a47eebd7fa3ba3551e239/index.json`。
- 兵营双步兵改造后（新源码，尚未重新打包）：12 项纯规则测试 12/12 通过；UE 编辑器回归 5/5 通过（`DirectView`、`GrayboxPlaythrough`、`GrayboxCoop`、`RoomLoopback`、`TwoPlayerSmoke`），其中五席混编局兵营先免费出剑士，再在第二槽训练枪兵，两个单位都从同一兵营出生，枪兵对骑兵首击 48。报告：`.build/ue-tests/583e1c5aa0fb4b8f8d90a5d5ca45664a/index.json`。另在编辑器 Development 图形窗口复验：大厅只有一个兵营角色；建造后 `T` 训练剑士、`Y` 训练枪兵，两个训练位同时进行（队伍面板 `2 train`，选中详情同时显示 `Training Swordsman` / `Training Spearman`），首个免费、第二个扣 40F/20W；`U` / `I` 显示两项步兵科技。证据：`.build/gui-smoke/20261209T001500/`（`lobby.png`、`barracks-ready.png`、`after-T.png`、`after-Y.png`、`units.png`）。`8d7970d0` Shipping 包不含此行为，不能作为双步兵发行证据；需要重新打包并重跑五进程菜单局、断线重连和 ZIP 试玩者路径。

## 对外验收（待实测）

- 两台未安装编辑器的 Windows 机器用同一 Shipping 包，验证双击、开房、加入、重连、结算和回房。
- 五位真人用兵营双步兵（剑士+枪兵，可同时训练）打一局，记录两种步兵首兵、首波、协作、受挫后回补、胜败、总用时与各自帧率/卡顿。
- 按[跨机与五人试玩记录](Playtest.md)执行并记录实测证据，再按 [Workplan](Workplan.md) 更新验收状态。本机联机不替代跨机或真人验收。
