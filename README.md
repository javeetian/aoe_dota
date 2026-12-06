# 帝国dota

一款借鉴《帝国时代 II》的 5 人合作 3D 即时战略游戏。每人从一名农民起家，五人共用经济、各自指挥一种部队，最终合力摧毁敌方主基地。

## 首版玩法

五个军事席位：**兵营（枪兵或剑士二选一）、靶场（弓兵）、马厩（骑士）、攻城工坊（冲车）、城堡（近卫）**。玩家开局锁定兵种，亲自指挥自己的部队，不另设指挥官单位。任意农民都能帮队友盖建筑；军事科技在兵种对应的生产建筑研究，经济科技在主基地研究。

首局让五个席位都在第一次 AI 骚扰前出兵，再配合拆前哨、争资源和推主基地。开局共享库存为各席位保留首建与首兵的成本，之后由全队决定钱先用来补兵还是研究。先验证五人俯视协作，再接入滚轮拉近后的第一人称单兵操控。

- [首发玩法与完整玩家体验](Docs/GameDesign.md)
- [软件架构：现状与目标](Docs/Architecture.md)
- [Workplan：里程碑、依赖与验收](Docs/Workplan.md)
- [启动、试玩和开发工作流程](Docs/Workflow.md)

## 启动试玩

在仓库根目录执行（需要 UE 5.8）：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\Scripts\Prototype.ps1 Play
```

进入房间按 `1` 选剑士、按 `Enter` 开始。单人可完整试玩：农民采集运回主基地，在地块上造兵营，训练剑士，拆前哨并摧毁敌方主基地。`Host` 默认开五人房，`Host -Players 2` 开两人开发房，队友用 `Join -Address <房主IP>` 加入。详细按键和联机示例见[工作流程](Docs/Workflow.md)。

这是 UE 开发版的 3D 俯视灰盒，尚未做第一人称、五人平衡试玩和独立发布包。

## 开发验证

启动脚本的 `Test` 动作编译编辑器并运行单机和联机回归。纯规则也可以不用 Unreal 独立验证：

```powershell
cmake -S . -B .build/rules
cmake --build .build/rules --config Debug
ctest --test-dir .build/rules -C Debug --output-on-failure
```
