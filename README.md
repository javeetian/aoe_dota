# 帝国dota

一款借鉴《帝国时代 II》的 5 人合作 3D 即时战略游戏。每人从一名农民起家，五人共用经济、各自指挥一种部队，最终合力摧毁敌方主基地。

## 首版玩法

五个军事席位：**兵营（步兵：剑士+枪兵，可同时训练）、靶场（弓兵）、马厩（骑士）、攻城工坊（冲车）、城堡（近卫）**。玩家开局锁定席位；兵营的两种步兵进对局后在兵营里选择。亲自指挥自己的部队，不另设指挥官单位。任意农民都能帮队友盖建筑；军事科技在席位对应的生产建筑研究，经济科技在主基地研究。

首局让五个席位都在第一次 AI 骚扰前出兵，再配合拆前哨、争资源和推主基地。开局共享库存为各席位保留首建与首兵的成本，之后由全队决定钱先用来补兵还是研究。可在俯视和自己单个单位的第一人称之间切换。

- [首发玩法与完整玩家体验](Docs/GameDesign.md)
- [首发版软件架构](Docs/Architecture.md)
- [Workplan：里程碑、依赖与验收](Docs/Workplan.md)
- [启动、试玩和开发工作流程](Docs/Workflow.md)
- [本机 Agent API（AI / 脚本控制）](Docs/AgentApi.md)
- [AI 3D 资产工厂（分国家）](Docs/AI_3D_Asset_Factory_Framework_V1.md)
- [地图系统与玩家 Map Mod](Docs/Maps.md)
- [Windows 打包、运行与验收](Docs/Release.md)

## 启动试玩

试玩者解压 Windows 包后双击 `EmpireDota.exe`，无需安装 UE。可先选 **Solo training** 熟悉操作；正式合作局由一人选 **Host LAN room**，另外四人按地址加入。

开发者也可以在仓库根目录执行（需要 UE 5.8）：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\Scripts\Prototype.ps1 Menu
```

先进入单人房，按 `1` 选兵营、`Enter` 开始。农民采集运回主基地，在地块上造兵营，训练剑士（`T`）或枪兵（`Y`），拆前哨并摧毁敌方主基地。一座兵营有剑士和枪兵两个独立训练位，首个步兵（任一种）免费。详细按键和联机示例见[工作流程](Docs/Workflow.md)。

五席位已用真实联机连接做本机自动化回归；五人真人平衡和两台干净 Windows 机器的跨机验收仍需独立完成。

## 开发验证

启动脚本的 `Test` 动作编译编辑器并运行单机和联机回归。纯规则也可以不用 Unreal 独立验证：

```powershell
cmake -S . -B .build/rules
cmake --build .build/rules --config Debug
ctest --test-dir .build/rules -C Debug --output-on-failure
```
