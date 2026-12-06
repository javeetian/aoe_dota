# Windows 构建与交付

试玩者使用整个 Win64 `Archive` 目录，或解压附带的 ZIP 后双击 `EmpireDota.exe`。不要只拷贝启动器；旁边的 `Engine`、`EmpireDota` 数据和运行库都要留在原处。不需要 Unreal Editor。首次启动如缺少 VC++ 运行库，可运行包内的 `Engine\Extras\Redist\en-us\vc_redist.x64.exe`。

菜单里可选单人训练、开五人局域网房、按地址加入。跨机器时填写房主的局域网 IPv4 或主机名，默认 UDP 7777；允许房主程序通过 Windows 防火墙。所有人使用同一份包。玩法和席位见 [GameDesign](GameDesign.md)，重连及重赛见 [Room](Room.md)。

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

## 对外验收

- 两台未安装编辑器的 Windows 机器用同一 Shipping 包，验证双击、开房、加入、重连、结算和回房。
- 五位真人分别用剑士和枪兵开局，记录首兵、首波、协作、受挫后回补、胜败、总用时与各自帧率/卡顿。
- 实测后按 [Workplan](Workplan.md) 补机器、包 SHA-256、联机方式和结果。本机自动化不替代以上环境和真人验收。
