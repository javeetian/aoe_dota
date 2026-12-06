# 帝国dota：软件架构

这是 UE 5.8 的可玩 3D 灰盒。独立运行是一席位试玩；联机由房主运行权威服务器，常规房间等五个不同军事席位就绪才开局。两种模式使用同一套规则、地图和指令。见[启动、操作和开发工作流程](Workflow.md)。

## 代码边界与状态归属

- **纯规则** — [MatchRules](../Source/EmpireDota/Public/Rules/MatchRules.h) 持有房间、角色、库存、起步预留、逻辑实体、人口和科技。它不依赖 Unreal，一局一个实例。由权威端串行推进；扣费和登记是同一次调用，拒绝的订单不扣款。逻辑实体 ID 在一局内不复用。兵种与生产建筑、科技归属、价格和耗时集中在 [RulesCatalog.h](../Source/EmpireDota/Private/Rules/RulesCatalog.h)。
- **UE 对局层** — [EmpireGameMode](../Source/EmpireDota/Private/EmpireGameMode.cpp) 分配玩家 ID、适配规则返回值、以每秒一个规则步推进施工、训练、研究和重生。[EmpireGameState](../Source/EmpireDota/Public/EmpireGameState.h) 复制房间、库存、队列及军队归属的只读快照；`OnMatchChanged` 通知读取方。不在快照里复制单位坐标。
- **UE 世界层** — [GrayboxGameMode](../Source/EmpireDota/Private/Graybox/EmpireGrayboxGameMode.cpp) 创建 [Arena](../Source/EmpireDota/Private/Graybox/EmpireGrayboxArena.cpp)。Arena 是唯一推进单位任务的权威对象，持有地块状态、寻路、采集、伤害和 AI。每个 [Piece](../Source/EmpireDota/Public/Graybox/EmpireGrayboxPiece.h) 复制位置和世界状态，如血量、载货量和剩余资源。Arena 用快照上的逻辑 ID 生成或清退己方单位，训练产物按 `SpawnBuildingId` 从实际生产建筑旁出现。
- **本地表现与交互** — [GrayboxController](../Source/EmpireDota/Private/Graybox/EmpireGrayboxController.cpp) 把键鼠操作转换为指令，维护选择框和俯视镜头。[GrayboxHUD](../Source/EmpireDota/Private/Graybox/EmpireGrayboxHUD.cpp) 读取快照和场上标记，显示库存、进度及指令结果。两者不决定出兵、资源到账或胜负。

## 一条指令如何生效

1. 客户端仅通过所属控制器发意图：`ServerSubmitCommand` 处理选席、准备、训练、研究；`ServerIssueWorldOrder` 处理移动、采集、交货、建造和攻击。不接受客户端指定的操作者身份、费用、伤害或胜负。
2. 世界校验开局阶段、每个单位归属、单位类型、目标 Actor 是否来自当前地图以及目的地是否合法。移动、工作和攻击在 `GrayboxPath.cpp` 使用同一套网格寻路；攻击必须先到射程且有通路，再按冷却结算。
3. [GrayboxTasks.cpp](../Source/EmpireDota/Private/Graybox/GrayboxTasks.cpp) 中，农民到采集点取有限货物，走回己方主基地才提交入库。改派期间货留在农民身上，重新采集前会先交旧货。农民抵达空地块后才再次验证、扣款和开工；地块 Actor 就地变成施工建筑。两个农民争同一地块时，先成功开工者占用地块，后到者不扣款。
4. 敌我主基地由服务端按实测扣血判定，零血后才提交胜负。打掉前哨或失去城堡不结束对局。终局停止规则推进和场上作战。断线保留归属和已受理的采集、战斗、队列；走向地块但未受理的施工，到场时仍会检查玩家连接。暂不支持认领原席位。

## 地图与后续接入

[DefaultEngine.ini](../Config/DefaultEngine.ini) 将空白 `/Engine/Maps/Entry` 作为入口，运行时由 [GrayboxMap.h](../Source/EmpireDota/Private/Graybox/GrayboxMap.h) 生成 27×17 格地形、资源、地块、中央前哨和双方主基地。地形装饰由各端用同一配方生成；资源、建筑和单位由服务端生成并复制。当前使用四邻域寻路、固定地块和简化的单位重叠处理。资产美化可先替换外观；若改通行面积或地图规则，需同步更改服务器判定和联机测试。

房主可用 URL 参数 `?EmpirePlayers=2` 启动两人开发局；常规五人局不需要这个参数。原型只有直连，无大厅匹配或独立服务器发布流程。待五人俯视实测后再接第一人称：镜头留在本地，单兵操控仍走同一套服务端归属、射程和冷却规则。

## 验证边界

- `Tests/` 直接运行纯规则：选席、五人起步、共用库存扣款、科技范围、训练人口、重生与归属、胜负。
- `EmpireDotaEditorTests` 仅编入编辑器。`GrayboxPlaythrough` 单机跑真实游戏；`GrayboxCoop` 启动五席位监听服务器联机局，由一个真实本机客户端跑同一流程，并验证五农民、跨玩家单位命令被拒、世界状态与胜负复制。`TwoPlayerSmoke` 保留双人规则适配冒烟测试，以可控的世界事件覆盖开局权限、出兵和经济科技同步。
- 无渲染自动化用来验证逻辑与网络；键鼠、镜头和 HUD 仍按[图形试玩流程](Workflow.md)检查。编译游戏目标不等于烘焙或打包发布。
