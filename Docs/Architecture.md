# 帝国dota：软件架构（现状与首发目标）

这是 UE 5.8 的可玩 3D 灰盒。独立运行是一席位试玩；联机由房主运行权威服务器，常规房间等五个不同军事席位就绪才开局。两种模式使用同一套规则、地图和指令。见[启动、操作和开发工作流程](Workflow.md)。

## 当前代码边界与状态归属

- **纯规则** — [MatchRules](../Source/EmpireDota/Public/Rules/MatchRules.h) 持有房间、角色、库存、起步预留、逻辑实体、人口和科技。它不依赖 Unreal，一局一个实例。由权威端串行推进；扣费和登记是同一次调用，拒绝的订单不扣款。逻辑实体 ID 在一局内不复用。兵种与生产建筑、科技归属、价格和耗时集中在 [RulesCatalog.h](../Source/EmpireDota/Private/Rules/RulesCatalog.h)。
- **UE 对局层** — [EmpireGameMode](../Source/EmpireDota/Private/EmpireGameMode.cpp) 分配玩家 ID、适配规则返回值、以每秒一个规则步推进施工、训练、研究和重生。[EmpireGameState](../Source/EmpireDota/Public/EmpireGameState.h) 复制房间、库存、队列及军队归属的只读快照；`OnMatchChanged` 通知读取方。不在快照里复制单位坐标。队伍信号作为独立字段复制，不为短时标记重建规则快照。
- **UE 世界层** — [GrayboxGameMode](../Source/EmpireDota/Private/Graybox/EmpireGrayboxGameMode.cpp) 创建 [Arena](../Source/EmpireDota/Private/Graybox/EmpireGrayboxArena.cpp)。Arena 是唯一推进单位任务的权威对象，持有地块状态、寻路、采集、伤害和 AI。每个 [Piece](../Source/EmpireDota/Public/Graybox/EmpireGrayboxPiece.h) 复制位置和世界状态，如血量、载货量和剩余资源。Arena 用快照上的逻辑 ID 生成或清退己方单位，训练产物按 `SpawnBuildingId` 从实际生产建筑旁出现。
- **本地表现与交互** — [GrayboxController](../Source/EmpireDota/Private/Graybox/EmpireGrayboxController.cpp) 把键鼠操作转换为指令，维护选择框和俯视镜头。[GrayboxHUD](../Source/EmpireDota/Private/Graybox/EmpireGrayboxHUD.cpp) 读取快照和场上标记，显示库存、进度及指令结果。两者不决定出兵、资源到账或胜负。

## 一条指令如何生效

1. 客户端仅通过所属控制器发意图：`ServerSubmitCommand` 处理选席、准备、训练、研究；`ServerIssueWorldOrder` 处理移动、采集、交货、建造、攻击和护卫。不接受客户端指定的操作者身份、费用、伤害或胜负。
2. 世界校验开局阶段、每个单位归属、单位类型、目标 Actor 是否来自当前地图以及目的地是否合法。移动、工作和攻击在 `GrayboxPath.cpp` 使用同一套网格寻路；攻击必须先到射程且有通路，再按冷却结算。
3. [GrayboxTasks.cpp](../Source/EmpireDota/Private/Graybox/GrayboxTasks.cpp) 中，农民到采集点取有限货物，走回己方主基地才提交入库。改派期间货留在农民身上，重新采集前会先交旧货。农民抵达空地块后才再次验证、扣款和开工；地块 Actor 就地变成施工建筑。两个农民争同一地块时，先成功开工者占用地块，后到者不扣款。
4. 敌我主基地由服务端按实测扣血判定，零血后才提交胜负。打掉前哨或失去城堡不结束对局。终局停止规则推进和场上作战。断线保留归属和已受理的采集、战斗、队列；走向地块但未受理的施工，到场时仍会检查玩家连接。暂不支持认领原席位。
5. 护卫只接受自有近卫和存活的其他席位单位；Arena 走跟随路径、写入可复制的目标 ID，并在远程伤害结算时检查距离和通路。每次至多选择一名近卫分担伤害；改派或目标阵亡会解除，指令不修改目标的归属或任务。

## 队伍信号

`ServerPlaceRallyMarker` 只发送格点。Arena 根据控制器确认来者的有效席位、对局阶段、地图边界和发送间隔；每席位最多保留一条标记，新标记替换旧标记。首波倒计时由服务端波次调度发布，基地告警只由扣血路径发布；客户端不能发布这两种信号。信号用 `GameState` 的对局秒数判断有效期，结束后不再展示，断线玩家的旧标记自然失效。客户端只负责绘制、投影和定位镜头。

## 地图与后续接入

[DefaultEngine.ini](../Config/DefaultEngine.ini) 将空白 `/Engine/Maps/Entry` 作为入口，运行时由 [GrayboxMap.h](../Source/EmpireDota/Private/Graybox/GrayboxMap.h) 生成 27×17 格地形、资源、地块、中央前哨和双方主基地。地形装饰由各端用同一配方生成；资源、建筑和单位由服务端生成并复制。当前使用四邻域寻路、固定地块和简化的单位重叠处理。资产美化可先替换外观；若改通行面积或地图规则，需同步更改服务器判定和联机测试。

房主可用 URL 参数 `?EmpirePlayers=2` 启动两人开发局；也可用 `?EmpireScenario=Rapid` 保留五个席位但使用快速民兵波次。默认五席位用 `5:00` 混合首波、强化前哨与内圈资源。敌方单位类型仅存在世界层，不是玩家兵种；[GrayboxOpposition.cpp](../Source/EmpireDota/Private/Graybox/GrayboxOpposition.cpp) 按视线、局部距离和目标类型搜索，平手按距离再按规则 ID，不掷随机数。原型只有直连，无大厅匹配或独立服务器发布流程。待五人俯视实测后再接第一人称：镜头留在本地，单兵操控仍走同一套服务端归属、射程和冷却规则。

UE 普通复制的客户端更新预算设为每秒 300 个客户端步，覆盖 60 Hz 监听服务器的四个远程连接。五席位回归同时检查各客户端的规则快照与实体 Actor；只同步名单还不算世界同步完成。

## 首发目标架构

首发仍用 UE 5.8 和权威监听服务器。各模块按下面的边界演进，避免把灰盒专用代码、房间状态和真实单位都塞进同一个 GameMode：

- **应用与会话**：计划用 `UGameInstanceSubsystem` 管理主菜单、开房/加入和地图切换。流程是主菜单 → 房间 → 加载 → 战斗 → 结算 → 回房；应用状态不等于 `MatchRules` 的对局阶段。回房保留连接，开新局时重建规则、世界和 ID。房主离开结束房间，不做热迁移。
- **席位与身份**：会话侧维护本房间玩家与席位映射，战斗侧仍使用规则玩家 ID。后续重连由服务器确认加入者确实拥有原席位，再绑定新 `PlayerController`；不接受客户端自报玩家 ID 来认领。断线冻结连续操控输入，保留已经受理的单位任务。
- **规则与数据**：纯 C++ 规则继续拥有兵种权限、库存、生产与研究和胜负。价格、工期、兵种对应只来自一份规则目录；HUD、QA 和规则测试使用同一份数据。UE 的地图和外观数据资产引用稳定 ID，保持模型、音效与规则数据分离，不能在 UI 再维护一份价格。
- **战场仿真**：把灰盒地图配方逐步换成关卡锚点与地图数据，世界层拆出导航/地块、单位任务/战斗、AI 波次。两种地图共用命令校验与世界事件入口；灰盒继续用于回归。AI 发出的移动和攻击也走战场的距离、冷却和障碍检查。
- **输入与表现**：俯视和第一人称是本地输入状态，不重新占有多个 Pawn。近景绑定单个存活自有规则单位；连续移动送方向意图，瞄准发送目标意图，服务器裁定位置、射程和伤害。镜头、动画、小地图和 HUD 全是状态读取方。掉线、死亡与退出时清除连续移动，队友任务不受影响。
- **结算与发布**：服务器记录首兵、关键战斗和胜败数据，终局生成战报给客户端，回房不保存单位或库存。打包明确包含首发战场、训练图和引用的表现资源；运行与联机验收不依赖编辑器。实现顺序和退出条件见 [Workplan](Workplan.md)。

## 验证边界

- `Tests/` 直接运行纯规则：选席、五人起步、共用库存扣款、科技范围、训练人口、重生与归属、胜负。
- `EmpireDotaEditorTests` 仅编入编辑器。`GrayboxPlaythrough` 验证单机快速场景；`GrayboxCoop` / `GrayboxCoopSpear` 各用一个监听房主和四个 PIE 客户端跑默认五席位场景，分别用剑士和枪兵，走真实生产、指令、首波防守及胜利复制，剑士阵容额外演练一次回补。`TwoPlayerSmoke` 保留双人规则适配检查，以可控的世界事件覆盖开局权限、出兵和经济科技同步。
- 无渲染自动化用来验证逻辑与网络；键鼠、镜头和 HUD 仍按[图形试玩流程](Workflow.md)检查。编译游戏目标不等于烘焙或打包发布。
