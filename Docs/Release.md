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

## v0.1.0 本机交付记录

- 发行包：`.build/packages/Win64/Shipping/20261206T142401Z-bb354b72/EmpireDota-Win64-Shipping.zip`（约 250 MiB）。同目录已有解压版 `Archive/EmpireDota.exe`；构建自干净提交 `368ab29`，UE 5.8.4。ZIP 的 SHA-256：`EE860345D56B579E6CDD8016CC1DCDB86C34FD2E1E7215634E8359035570673E`。
- Windows 10 19044 上直接运行根目录 Shipping EXE（无启动参数），从主菜单进入石脊关。手动完成采集、造兵、拆前哨和敌方主基地，`02:02` 胜利，战报显示首兵 `01:17`、交付 140 木材，按 Enter 回到第 2 局。滚轮切入第一人称、Esc 恢复俯视均正常。随后从主菜单建立五人房，确认该进程监听 UDP 7777；未改防火墙设置，也没有在此步骤做跨机连接测试。
- Development 独立进程日志：`.build/packaged-smoke/20261206T142224Z-af79d0ec/`。快速局客机在 `01:09` 击破敌方主基地；闲置局 AI 在 `02:43` 击破己方主基地。两局的房主和客机均验证目标零血及胜败，回同一房间后保留身份、重置战场与统计。时间为对局钟，不是正式局的节奏样本。
- 最终游戏源版本通过 10 项纯规则测试和 6 项 UE 自动化，包括两种五席阵容、双视角和断线认领。报告：`.build/ue-tests/dd9606b36f7a47eebd7fa3ba3551e239/index.json`。

## 对外验收（待实测）

- 两台未安装编辑器的 Windows 机器用同一 Shipping 包，验证双击、开房、加入、重连、结算和回房。
- 五位真人分别用剑士和枪兵开局，记录首兵、首波、协作、受挫后回补、胜败、总用时与各自帧率/卡顿。
- 实测后按 [Workplan](Workplan.md) 补机器、包 SHA-256、联机方式和结果。本机自动化不替代以上环境和真人验收。
