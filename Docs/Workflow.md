# 帝国dota：启动、试玩和开发工作流程

## 开一局

**Windows 包**：解压整个 ZIP，双击 `EmpireDota.exe`。从主菜单进入 **Solo training**，或由一人选 **Host LAN room**、其他人按房主地址加入。不需要 UE 编辑器；分发包和运行库见[交付说明](Release.md)。

**开发环境**：在仓库根目录用 Windows PowerShell 执行，打开主菜单：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\Scripts\Prototype.ps1 Menu
```

使用已安装的 UE 5.8，启动 1280×800 的独立游戏窗口。主菜单可以开房、按地址加入、单人训练、重连和设置显示或基地警报音。`Play` 直接进入单人房；编辑器三角形 **Play** 也是快速进房。首次没有编辑器模块时，脚本会先编译。UE 安装在自定义路径时，用 `-EngineRoot 'D:\Epic Games\UE_5.8'`，也可设 `UE_ROOT`。编辑状态中的 `Entry` 是空图，场景在运行时生成。

### 单人走通一局

1. 在房间按 `1` 选择兵营，按 `Enter` 开始。
2. 按 `F` 选中农民，右键点击 `Wood`。农民走到资源点后把木材搬回 `Main Base`；看顶部木材增加，再下达建造指令。
3. 按 `B`，左键点击灰色地块。当前席位默认建兵营，也可在放置状态按 `1` 指定。农民到位后开始施工，兵营工期约 35 秒，当前席位的第一座建筑用起步预留。
4. 施工完成后，选中 `Barracks` 按 `T` 训练剑士，或按 `Y` 训练枪兵；两种兵各占一个训练位，可以同时训练。首个步兵（任一种）用起步预留。农民施工期间不能接另一项工作，建好后可以继续采集。
5. 按 `G` 选军队，按住 `D` 把镜头向右移，可用滚轮拉远。右键 `Enemy Outpost` 拆前哨，再右键更右边的 `Enemy Main Base`。敌方主基地归零后出现 `VICTORY`；前哨不是胜负目标，可绕行。

结算可查看用时、各席首兵、训练总数与交付资源。房主可点 **Return everyone to room** 或按 `Enter`，原连接保留，可以重新选席位、准备并开下一局。对局中俯视按 `Esc` 打开退回主菜单的选项，不暂停其他人。重连的凭证保存在本次运行中，详见[房间说明](Room.md)。

### 键鼠速查

- 房间：`1` 兵营、`2` 弓兵、`3` 骑士、`4` 冲车、`5` 近卫；`Enter` 切换准备。
- 镜头与选择：`WASD` 平移，滚轮缩放；左键点选或拖框选中自己的单位，`F` 选农民，`G` 选全部军队。
- 编队与小地图：在俯视下 `Ctrl+1–9` 保存编队，`1–9` 召回，快速连按两次定位。点击右下小地图可定位 `HOME`、`OUTPOST` 或 `GOAL`；小地图不会下达部队指令。
- 第一人称：只选中一个自己的存活单位，滚轮推到最近后再向前滚一格。鼠标转向、`WASD` 移动、左键瞄准点击；农民可交货或采集，近卫可护卫，其余兵种可攻击。向后滚、`Esc` 或单位阵亡恢复俯视，`Space` 恢复俯视并定位队伍信号。切换本身不会停止原任务。
- 右键按目标工作：地面移动，资源点采集，己方主基地让农民交货，敌方单位或建筑攻击；选中自己的近卫时，右键队友单位即可护卫。近卫跟随并分担近处的远程伤害，给它下达其他命令即可取消。
- 建造：`B` 开启；可以按 `1` 兵营、`2` 靶场、`3` 马厩、`4` 攻城工坊、`5` 城堡改选；左键空地块确认，`B` 或右键取消。
- `T` / `Y` 在选中的本职业生产建筑训练第一种/第二种兵（兵营：剑士/枪兵，其他席位只有第一种）；`U` / `I` 在主基地研究携带量，或在本席位生产建筑研究第一项/第二项军技（兵营：剑士护甲/枪兵反骑）。选中建筑可查看效果、费用和工期；研究使用共享库存，不能花起步预留。每座建筑一次只能研究一项。
- `R` 在鼠标位置放集结标记，全队可见，有效 12 个对局秒；每人同一时间只有一条。`Space` 按「遇袭主基地 → 首波预告的中路 → 最新有效集结标记 → 己方主基地」定位。标记和定位都不改单位任务。

## 两人开发局与五人合作房

在房主和客户端机器分别运行下列命令。两人本机测试可以用 `127.0.0.1`，跨机器将它替换为房主的局域网 IPv4 地址。双方使用同一份项目版本。

```powershell
# 房主：两人开发局；去掉 -Players 2 即为正常五人房
powershell -NoProfile -ExecutionPolicy Bypass -File .\Scripts\Prototype.ps1 Host -Players 2
# 每台客户端
powershell -NoProfile -ExecutionPolicy Bypass -File .\Scripts\Prototype.ps1 Join -Address 127.0.0.1
```

默认端口为 UDP 7777。如果端口被占或局域网无法直连，先确认房主已进房并且防火墙允许该端口；改端口时房主和加入端加同一个 `-Port`。每人选不同席位并按 `Enter`。五人局可分配 `1`、`2`、`3`、`4`、`5`，开局只允许控制自己的一个农民和该席位的兵种；兵营席位可训练剑士和枪兵。两人局只需两人准备，但没有 AI 队友填剩余席位。

协作检查：一个客户端把鼠标移到地面按 `R`，另一个把镜头移开再按 `Space`，确认能找回标记。默认五席位 `4:30` 显示 `FIRST RAID IN` 倒计时，`Space` 定位中路；`5:00` 民兵、骑兵、弓兵从敌侧出发。主基地实际掉血才显示 `MAIN BASE UNDER ATTACK` 并响起提示音；持续受击不会反复响。此时 `Space` 优先定位基地，仍须玩家亲自派兵。

单人、小房仍使用 `1:50` 单民兵首波（`1:35` 预告）。需要五个实际连接但快速走局时，用 `Host -Rapid`；席位和权限不变，兵营首个步兵任选剑士或枪兵。快速局不能代替默认五席位的节奏检查。

## 开发变更怎么走

1. **改规则前先确定验收场景。** 价格、工期和科技关系改 `RulesCatalog.h`；归属、扣费、计时及胜负改 `MatchRules` 并更新 `Tests/`。地形、资源点、AI 与战斗改 `Private/Graybox/`；新增网络指令同时覆盖拒绝路径和真实客户端路径。
2. **快跑纯规则。** 在支持 C++20 的 MSVC 环境、安装 CMake 3.20+ 后执行。若 `cmake` 不在 PATH，可使用 Visual Studio 中附带的 CMake 和 CTest。

```powershell
cmake -S . -B .build/rules
cmake --build .build/rules --config Debug
ctest --test-dir .build/rules -C Debug --output-on-failure
```

3. **重新编译并跑 UE 回归。** 先关闭正在运行的游戏或编辑器，避免 Windows 锁住 DLL。`Test` 验证单人快速场景、五席混编步兵阵容、双视角、重连重赛和双人规则适配。联机用真实 PIE 网络连接，必要时加速对局钟。按 `.build/ue-tests/<本次运行 ID>/index.json` 判断通过与否；首建、首兵、首波、防守、回补和胜利秒数见报告的 `M1` 条目或 `Saved/Logs/`。脚本操控各客户端，不算五位真人验收。

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\Scripts\Prototype.ps1 Test
# 仅编译编辑器，或验证 Win64 游戏目标
powershell -NoProfile -ExecutionPolicy Bypass -File .\Scripts\Prototype.ps1 Build
powershell -NoProfile -ExecutionPolicy Bypass -File .\Scripts\Prototype.ps1 Build -Target Game
```

4. **回到有画面的试玩。** 改镜头、鼠标、HUD 或地图后执行 `Play` 走一遍上面的单人流程；改权限、共享资源或同步时，加跑两人 `Host` / `Join`。发起五人试玩时记录五人的首兵时间（兵营分别记剑士/枪兵）、第一次拆前哨的分工和失利后能否重新组织进攻。
5. **验证后分阶段提交。** 更新 [Workplan](Workplan.md) 的验证状态与报告路径，每个通过回归的阶段单独提交。生成的 `.build/`、`Saved/` 和 `Binaries/` 不入 Git。
6. **发行前用独立包复测。** 先构建 Development 包，用两个真实 EXE 验证胜利、失败和回房；再用已提交的版本生成 Shipping ZIP，直接启动包里的根目录 EXE，检查菜单、场景和输入。命令和验收记录见[交付说明](Release.md)。

编译需要 UE 5.8、MSVC、Windows SDK 和 .NET Framework SDK。遇到 `Could not find NetFxSDK install dir`，用 Visual Studio Installer 安装 **.NET Framework 4.8 SDK**。`Play` 使用 UE 的开发运行环境；`Build -Target Game` 只生成游戏二进制，不能当独立发布包运行。

分阶段功能与验收标准见 [Workplan](Workplan.md)。
