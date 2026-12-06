# 帝国dota：软件架构

## 当前状态

这是 UE5 工程和可独立运行的对局规则原型，不是已有地图的可玩版本。规则核心已覆盖房间选位、起步额度、建造和训练计时、两类科技、农民重生、断线时保留单位归属及胜负结算。UE 工程已有命令、状态复制和世界事件入口；灰盒地图、世界 Actor、真实采集与寻路、战斗、AI、HUD、镜头和重连认领尚未接入。

## 代码边界

- **规则核心** — [MatchRules.h](../Source/EmpireDota/Public/Rules/MatchRules.h) 与 [MatchRules.cpp](../Source/EmpireDota/Private/Rules/MatchRules.cpp)。纯 C++20，不依赖 Unreal；每局一个实例，由权威端串行调用。它持有角色、库存、逻辑实体、人口和研究状态。成功校验后在同一次调用中完成扣费与登记，拒绝的订单不扣款。实体 ID 在一局内不复用。
- **配置** — [RulesCatalog.h](../Source/EmpireDota/Private/Rules/RulesCatalog.h)。集中维护兵种和建筑对应关系、价格和耗时。训练与军事研究使用同一份对应关系；经济科技、军事科技分别按队伍和玩家记录。当前两项科技可由世界层读取携带量或护甲加成。
- **命令入口** — `AEmpirePlayerController::ServerSubmitCommand` 接收选席、准备、训练和研究意图。客户端不传玩家归属或价格，`AEmpireGameMode` 按所属控制器取服务端分配的玩家 ID。准备齐全自动开局；逻辑时钟每秒推进一次建造、生产、研究和重生，不负责逐帧移动。
- **状态出口** — `AEmpireGameState::Snapshot` 复制友方对局摘要：席位、余额和预留、建筑队列、科技效果、单位 ID 及归属。`OnMatchChanged` 通知读取方，命令结果单独回发给发起者。这个摘要不承载单位坐标；接入世界后由服务端 Actor 复制位置等高频状态。
- **世界层（下一步）** — 处理地图摆放、采集、寻路、战斗和 AI。移动、攻击和护卫指令接入时，权威世界先调用 `CanCommandUnit` 校验发令者，再校验地形和目标。镜头、选择、建造预览和 HUD 留在客户端。

## 如何接第一张图

1. 在 UE 中新建灰盒关卡，放置双方主基地锚点、资源点和一条正面路线加侧路。服务端按逻辑 ID 绑定己方主基地、农民与训练完成的单位；同一 ID 只接一个 Actor。逻辑实体消失时清理对应 Actor。
2. 采集和步行由世界层处理。农民真实运回资源时，服务端调用 `ReportResourceDelivered`；客户端没有直接加库存的命令。
3. 建造从客户端提交位置意图开始。服务端确认地块、通行、农民到位，并预留地块和施工 Actor 后，才调用 `BeginValidatedConstruction` 扣费和开始计时。拒绝时释放预留；接受时用返回的建筑 ID 绑定世界对象。不能把该方法暴露成跳过地图校验的客户端 RPC。
4. 服务端确认单位或建筑被摧毁后调用对应的 `Report*` 方法。敌方主基地确实被摧毁才发胜利事件。蓝图可以迭代地图、镜头和演出，所有玩法结算仍由服务端完成。
5. 跑通单机采集到拆基地，再试两人共享经济，最后按[首版玩法](GameDesign.md)先进行五人俯视试玩，再接完整的双视角。

UE 原型先用监听服务器。单机、两人联机调试可在 `AEmpireGameMode` 的测试蓝图子类把 `RequiredPlayers` 改为 1 或 2，常规局默认 5。断线保留部队归属和已受理的生产、研究。接入世界层后，断线还应清除手动移动输入，保留未中断的采集、防守任务；后续接入会话身份后实现原席位重连。

## 开发验证

不安装 Unreal 也能验证上述规则。用支持 C++20 的编译器和 CMake 3.20+，在仓库根目录执行：

```powershell
cmake -S . -B .build/rules
cmake --build .build/rules --config Debug
ctest --test-dir .build/rules -C Debug --output-on-failure
```

### UE 5.8 编辑器

已在 UE 5.8.4 编译通过 Win64 Development 的游戏与编辑器目标，并通过本机双人 PIE 测试。

Windows 下编译编辑器目标需要兼容的 MSVC 工具链、Windows SDK 和 **.NET Framework SDK**。如果 UBT 提示 `Could not find NetFxSDK install dir`，在 Visual Studio Installer 的「单个组件」里安装 **.NET Framework 4.8 SDK**；UE 自带的 .NET SDK 不提供它。

将 `$UE` 替换为本机 UE 5.8 安装目录，在项目根目录执行：

```powershell
$UE = 'C:\path\to\UE_5.8'
& "$UE\Engine\Build\BatchFiles\Build.bat" EmpireDotaEditor Win64 Development "-Project=$PWD\EmpireDota.uproject" -WaitMutex -NoHotReloadFromIDE
```

编译成功后可打开 [EmpireDota.uproject](../EmpireDota.uproject)，也可以在项目根目录运行同一个双人冒烟测试：

```powershell
& "$UE\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "$PWD\EmpireDota.uproject" /Engine/Maps/Entry `
    -Unattended -NullRHI -NoSound -NoSplash -stdout `
    '-ExecCmds=Automation RunTests EmpireDota.Editor.TwoPlayerSmoke' `
    '-TestExit=Automation Test Queue Empty' "-ReportExportPath=$PWD\.build\ue-smoke"
```

`EmpireDotaEditorTests` 仅编入编辑器。测试用引擎自带的空白关卡启动监听服务器与一个通过本机网络连接的客户端，检查席位冲突、准备开局、单位归属、跨兵种造兵被拒、正常出兵、经济科技同步和胜利同步。建造到位、资源交付与敌方主基地被摧毁由测试触发，尚不验证真实采集、战斗或地图。报告见 `.build/ue-smoke/index.json`。
