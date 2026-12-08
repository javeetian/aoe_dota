# 帝国dota：首发版软件架构

游戏基于 UE 5.8。单人训练使用一席位；联机由房主运行权威服务器，常规房间等五个不同军事席位就绪才开局。两种模式使用同一套规则、地图和指令。见[启动、操作和开发工作流程](Workflow.md)。

## 分层

客户端只发意图。权威端由对局适配调用纯规则记账，并由战场推进单位。快照不含坐标；位置、血量和载货在 `Piece` 上复制。

```mermaid
flowchart TB
    subgraph local["本机"]
        Menu["SEmpireRoomMenu"]
        Ctrl["GrayboxController<br/>DirectView · Steering"]
        HUD["GrayboxHUD · TacticalHUD"]
        Room["EmpireRoomSubsystem<br/>菜单 · 进图 · 超时 · 重连"]
    end

    subgraph authority["权威端"]
        RPC["PlayerController RPC<br/>ServerSubmitCommand · ServerIssueWorldOrder"]
        Match["EmpireGameMode · EmpireGameState<br/>席位凭证 · 只读快照"]
        Rules["MatchRules · RulesCatalog<br/>库存 · 队列 · 科技 · 胜负"]
        World["Arena · Piece · GrayboxMap<br/>寻路 · 任务 · 伤害 · AI · 石脊关"]
    end

    Menu --> Room
    Ctrl --> Room
    HUD --> Room
    Room -->|"键鼠意图"| RPC
    RPC --> Match
    Match --> Rules
    Match --> World
    Rules -->|"登记与扣费"| World
    World -->|"Piece 位置与状态"| HUD
    Match -->|"快照：房间、库存、队列"| HUD
```

## 当前代码边界与状态归属

- **纯规则** — [MatchRules](../Source/EmpireDota/Public/Rules/MatchRules.h) 持有房间、席位、库存、起步预留、逻辑实体、人口和科技。它不依赖 Unreal，一局一个实例。由权威端串行推进；扣费和登记是同一次调用，拒绝的订单不扣款。逻辑实体 ID 在一局内不复用。席位即权限：每席位可训练目录中该生产建筑的兵种，兵营有两个训练槽（剑士、枪兵各一），其他建筑一个；两个步兵科技也按席位开放。兵种与生产建筑、科技归属、价格和耗时集中在 [RulesCatalog.h](../Source/EmpireDota/Private/Rules/RulesCatalog.h)。
- **UE 对局层** — [EmpireGameMode](../Source/EmpireDota/Private/EmpireGameMode.cpp) 分配玩家 ID、适配规则返回值、以每秒一个规则步推进施工、训练、研究和重生。[EmpireGameState](../Source/EmpireDota/Public/EmpireGameState.h) 复制房间、库存、队列及军队归属的只读快照；建筑快照用 `TrainingJobs` 数组携带同一建筑的两个训练槽，玩家快照不再携带单一兵种。`OnMatchChanged` 通知读取方。不在快照里复制单位坐标。队伍信号作为独立字段复制，不为短时标记重建规则快照。
- **UE 世界层** — [GrayboxGameMode](../Source/EmpireDota/Private/Graybox/EmpireGrayboxGameMode.cpp) 创建 [Arena](../Source/EmpireDota/Private/Graybox/EmpireGrayboxArena.cpp)。Arena 是唯一推进单位任务的权威对象，持有地块状态、寻路、采集、伤害和 AI。每个 [Piece](../Source/EmpireDota/Public/Graybox/EmpireGrayboxPiece.h) 复制位置和世界状态，如血量、载货量和剩余资源。Arena 用快照上的逻辑 ID 生成或清退己方单位，训练产物按 `SpawnBuildingId` 从实际生产建筑旁出现。
- **本地表现与交互** — [GrayboxController](../Source/EmpireDota/Private/Graybox/EmpireGrayboxController.cpp) 把键鼠操作转换为指令，维护选择框、编队和俯视镜头。[GrayboxHUD](../Source/EmpireDota/Private/Graybox/EmpireGrayboxHUD.cpp) 读取快照和世界对象，显示库存、农民任务、队伍生产、小地图和训练引导。点击小地图只定位镜头，两者不决定出兵、资源到账或胜负。

## 一条指令如何生效

1. 客户端仅通过所属控制器发意图：`ServerSubmitCommand` 处理选席、准备、训练、研究；`ServerIssueWorldOrder` 处理移动、采集、交货、建造、攻击和护卫。不接受客户端指定的操作者身份、费用、伤害或胜负。
2. 世界校验开局阶段、每个单位归属、单位类型、目标 Actor 是否来自当前地图以及目的地是否合法。移动、工作和攻击在 `GrayboxPath.cpp` 使用同一套网格寻路；攻击必须先到射程且有通路，再按冷却结算。
3. [GrayboxTasks.cpp](../Source/EmpireDota/Private/Graybox/GrayboxTasks.cpp) 中，农民到采集点取有限货物，走回己方主基地才提交入库。改派期间货留在农民身上，重新采集前会先交旧货。农民抵达空地块后才再次验证、扣款和开工；地块 Actor 就地变成施工建筑。两个农民争同一地块时，先成功开工者占用地块，后到者不扣款。
4. 敌我主基地由服务端按实测扣血判定，零血后才提交胜负。打掉前哨或失去城堡不结束对局。终局停止规则推进和场上作战。断线保留归属、已受理的场上任务与队列；已受理的建造指令到地块时仍须重新验证占用和支付。重新绑定原席位后续接已有单位。
5. 护卫只接受自有近卫和存活的其他席位单位；Arena 走跟随路径、写入可复制的目标 ID，并在远程伤害结算时检查距离和通路。每次至多选择一名近卫分担伤害；改派或目标阵亡会解除，指令不修改目标的归属或任务。

## 队伍信号

`ServerPlaceRallyMarker` 只发送格点。Arena 根据控制器确认来者的有效席位、对局阶段、地图边界和发送间隔；每席位最多保留一条标记，新标记替换旧标记。首波倒计时由服务端波次调度发布，基地告警只由扣血路径发布；客户端不能发布这两种信号。信号用 `GameState` 的对局秒数判断有效期，结束后不再展示，断线玩家的旧标记自然失效。客户端只负责绘制、投影、定位镜头和在新一轮遇袭信号开始时播放提示音。静音只写本机配置。

## 地图与后续接入

[DefaultEngine.ini](../Config/DefaultEngine.ini) 将空白 `/Engine/Maps/Entry` 作为入口。[GrayboxMap.h](../Source/EmpireDota/Private/Graybox/GrayboxMap.h) 在运行时生成「石脊关」（Stonepass）的 27×17 战场：地形、资源、地块、前哨和双方主基地。正式房和训练房共用网格，并选用不同的资源、守军及波次配置。资源、建筑和单位由服务端生成并复制；路面、岩石、天空、单位装配与动作由各端绘制，无需在仓库提交生成场景。

战场仍用四邻域寻路、固定地块和简化的单位重叠处理。低模外观禁用碰撞，保持原有查询代理和通行格；无渲染运行则跳过外观装配。真实攻击用非可靠多播触发短动画，不参与伤害结算，丢失视觉包不改变战果。

房主可用 URL 参数 `?EmpirePlayers=2` 启动两人开发局；也可用 `?EmpireScenario=Rapid` 保留五个席位但使用快速民兵波次。默认五席位用 `5:00` 混合首波、强化前哨与内圈资源。敌方单位类型仅存在世界层，不是玩家兵种；[GrayboxOpposition.cpp](../Source/EmpireDota/Private/Graybox/GrayboxOpposition.cpp) 按视线、局部距离和目标类型搜索，平手按距离再按规则 ID，不掷随机数。首发使用局域网地址直连，无在线匹配或独立服务器发布流程。

## 双视角与单兵操控

`GrayboxDirectView.cpp` 在本地绑定单个存活的自有单位，保存原有俯视焦点与缩放，只在自己的画面里隐藏近景单位模型。切入、切出不会改世界订单。`GrayboxSteering.cpp` 在服务器校验该控制器的席位和单位，输入用不可靠的方向采样传输，有 0.45 对局秒有效期；退出/重新进入用可靠消息及递增会话号阻止旧采样影响新单位。非零方向才替换该单位的当前任务，持续输入以单位本身速度和同一张通行网格分步前进。掉线、单位死亡和终局都不能继续推进近景输入。

点击送的是瞄准方向。权威端从单位当前位置重做命中检验，近景与俯视共用 `Strike` 的阵营、射程、遮挡、冷却和伤害判定。近景不会按点击频次绕过冷却，也不会让客户端报告命中结果。

UE 普通复制的客户端更新预算设为每秒 300 个客户端步，覆盖 60 Hz 监听服务器的四个远程连接。五席位回归同时检查各客户端的规则快照与实体 Actor；只同步名单还不算世界同步完成。

## 首发模块边界

各模块按下面的边界演进，避免把房间状态、规则与世界单位都塞进同一个 GameMode：

- **应用与会话**：`UEmpireRoomSubsystem` 管理原生菜单、房间显示、地图进入以及断线后返回主菜单。应用状态独立于 `MatchRules` 的阶段。回房保留连接，清空选择与准备并重建对局；逻辑实体 ID 在房间生命周期内不复用。房主离开结束房间，不做热迁移。
- **席位与身份**：服务端登录后审核随机席位凭证，只允许认领未连接的席位。凭证仅在所属控制器的 RPC 传送，不进 URL、复制快照或磁盘；客户端退出程序会遗失。断线终止连续操控输入，已受理的单位任务继续。实现与命令见 [Room](Room.md)。
- **规则与数据**：纯 C++ 规则拥有席位权限、库存、生产、研究和胜负。价格、工期、席位可训练兵种和科技效果只来自规则目录；`SeatTrains` / `TrainingSlotFor` / `ResearchForSeat` 提供席位、槽位和科技解析，建筑的研究提示直接读取目录。`GrayboxResearch.cpp` 按规则单位 ID 获取权威加成，俯视和近景的移动及攻击都读同一套结果。地图与外观数据保持独立，不能在 UI 再维护一份价格。
- **战场仿真**：正式与训练配置共用同一套导航/地块、单位任务/战斗、AI 波次和指令校验。AI 的移动和攻击也走战场的距离、冷却和障碍检查；迭代地图时同步维护可达性和联机测试。
- **输入与表现**：俯视和第一人称是本地输入状态，不重新占有多个 Pawn。近景绑定单个存活自有规则单位；连续移动送方向意图，瞄准发送目标意图，服务器裁定位置、射程和伤害。镜头、动画、小地图和 HUD 全是状态读取方。掉线、死亡与退出时清除连续移动，队友任务不受影响。
- **结算与发布**：服务端从实际资源交付和单位生成路径按 `RoundNumber` 记录每席的交付、训练总数与首兵时间，独立于规则快照复制给客户端。结算把这些统计与用时、主基地胜败一起展示。断线认领继续同轮统计，回房清空统计、单位及库存。实现顺序和退出条件见 [Workplan](Workplan.md)。

## 验证边界

- `Tests/` 直接运行纯规则：选席、五人起步、共库扣款、兵营双训练槽、两项步兵科技、训练人口、重生与归属、胜负。
- `EmpireDotaEditorTests` 仅编入编辑器。`GrayboxPlaythrough` 验证单机快速场景；`GrayboxCoop` 用一个监听房主和四个 PIE 客户端跑默认五席位场景，兵营同时训练剑士和枪兵，走真实生产、指令、首波防守及胜利复制，兵营用枪兵打骑兵验证 48 点反骑伤害，另演练一次回补。`TwoPlayerSmoke` 保留双人规则适配检查，以可控的世界事件覆盖开局权限、出兵和经济科技同步。
- `DirectView` 用监听主机与一个真实客户端检查近景归属、切入时继续采集、队友指令、移动租期、视角恢复、射程/伤害/冷却与单位死亡。`RoomLoopback` 检查真实重连、原有任务、胜败重赛和房主离场。无渲染自动化验证逻辑与网络；键鼠、镜头和 HUD 仍按[图形试玩流程](Workflow.md)检查。
- Win64 打包显式烘焙入口与 native 场景引用的基础形状。`PackagedSmoke` 用两对独立 Development 进程验证真实 UDP 连接、交付与训练统计、主基地胜败、同房重赛；测试驱动不编入 Shipping。运行库、复现命令和验收范围见[交付说明](Release.md)。
