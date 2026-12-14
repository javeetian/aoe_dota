# AI 3D 游戏资产自动化工厂方案

**版本：** V1.0\
**日期：** 2026-12-14\
**目标引擎：** Unreal Engine 5\
**建模工具：** Blender\
**首个示范资产：** 法兰西剑士（单人步兵占位，打通管线）\
**后续示范：** 法兰西皇家重骑兵（骑士 + 战马，双骨架）

## 1. 项目目标

建设一套面向自研 RTS 游戏的 AI 3D
资产自动化生产系统。用户提供单位需求和参考图，系统自动生成 3D
候选模型，经过 Blender 自动处理、骨骼动画制作、UE5
导入组装和质量验收，最终形成可在自研游戏中使用的真实 3D 资产。

游戏按**国家**区分外观：同一逻辑兵种（剑士、骑士等）在不同国家有独立模型与配色，内容路径为
`/Game/Units/{Nation}/{Unit}/`。运行时选国与玩法绑定后接入；资产工厂从第一天就按国家键生产，避免事后拆分。

### 已确定条件

  项目         方案
  ------------ ----------------------------------------
  游戏引擎     Unreal Engine 5.8
  游戏类型     自研 RTS（分国家）
  镜头         AoE2 风格斜 45°视角 + 自由旋转 3D 视角
  同屏规模     数百个单位
  自动化目标   阶段化流水线（先可重复，再提高无人值守比例）
  风格参考     Age of Empires II: Definitive Edition
  首个资产     法兰西剑士（infantry / swordsman）
  建模自动化   Blender Python API、后台模式；无 Blender 时先出 OBJ 占位

**范围说明：** 本项目为自研游戏制作真正的 3D 模型，不是制作 AoE2:DE
模组；不需要 SLD、16 方向精灵图、DAT 文件或 AoE2 模组导出。

## 2. 总体架构

``` text
用户需求 / 参考图
       |
       v
AI 总控 Agent
       |
       v
任务编排服务
       |
       +--> 概念设计 Agent
       |         |
       |         v
       |      角色设定 / 三视图
       |
       +--> AI 3D 生成模块
                 |
                 v
             候选模型
                 |
                 v
       Blender 后台自动化 Worker
       - 网格清理与检查
       - 重拓扑 / 简化
       - UV 展开
       - 材质与贴图
       - 骨骼绑定
       - 动画处理
       - LOD
       - FBX 导出
                 |
                 v
          UE5 Editor 自动化
       - 导入 Skeletal Mesh
       - 材质与贴图配置
       - Skeleton / Physics Asset
       - LOD / 动画资源
       - Blueprint 组装
       - 自动验证
                 |
                 v
          QA 报告 / 版本资产库
```

### 推荐技术栈

  模块         技术建议
  ------------ ------------------------------------------------------
  主控服务     Python
  API          FastAPI
  任务队列     Celery + Redis
  数据库       PostgreSQL
  3D 自动化    Blender Python API（`bpy`）
  AI 3D 生成   TRELLIS、Hunyuan3D 等候选方案，需实测
  UE5 自动化   Unreal Editor Python / Editor Utility / 命令行自动化
  交换格式     FBX
  配置         YAML + JSON Schema
  日志         JSON 日志 + Markdown/HTML 报告

以上为建议选型，模型显存需求、输出质量、版本兼容和商业许可均需实测核查。

## 3. 自动化原则

### 3.1 Blender 尽量不使用鼠标自动化

Blender 任务优先使用 `bpy` 脚本和后台模式执行：

``` powershell
blender.exe --background --python scripts/build_character.py -- --config configs/french_knight.yaml
```

导入、清理、UV、材质、骨骼、动画、LOD 和导出尽量通过 Python API
完成。图形界面主要用于人工抽检和疑难问题处理。

UE5 侧使用 Editor Python、Editor Utility 等编辑器自动化能力。注意 Editor
Python 是编辑器侧工具，不是游戏运行时功能。

### 3.2 阶段化流水线

每个阶段必须有独立输入、输出、日志和验收条件。失败时从失败阶段重试，不应无条件重新生成整个资产。

建议任务状态：

-   `PENDING`：等待执行
-   `RUNNING`：执行中
-   `SUCCEEDED`：阶段成功
-   `FAILED`：阶段失败
-   `RETRYING`：重试中
-   `REJECTED`：质量验收不通过
-   `PUBLISHED`：正式入库

### 3.3 版本保护

-   保留 AI 原始输出。
-   每次处理使用独立版本目录，不覆盖已验收资产。
-   只有通过 QA 的版本才能发布。
-   记录生成模型、模型版本、参数、输入参考图、脚本版本和许可证。
-   保留失败日志，支持复现和阶段级重试。

## 4. 国家与首个资产

### 4.1 国家键

每个国家维护独立配色与造型变体。工厂配置见
`tools/asset_factory/nations.yaml` 与 `configs/<nation>_<unit>.yaml`。

同一 `unit`（如 `swordsman`）在 `france` / `britain` / …
下各有一份资产；禁止把“换材质颜色”当作唯一差异的长期方案——轮廓、盔甲形制和挂件也应随国家变化，配色只是第一阶段占位手段。

建议 UE 目录：

``` text
/Game/Units/
├── France/Swordsman/
├── France/Knight/          # 后期：Rider + Horse
├── Britain/Swordsman/
└── ...
```

### 4.2 Phase 1 首个资产：法兰西剑士

单人步兵、单骨架（后续再绑），先打通 **占位 mesh → 报告 →（可选）Blender FBX → UE 静态网格导入**。

美术方向：受 AoE2:DE 启发的风格化写实 RTS；远距离轮廓清楚；法兰西蓝金主次色。盾牌与短剑作为道具块，不先做独立 Socket。

对照配置：`tools/asset_factory/configs/france_swordsman.yaml`。可用
`britain_swordsman` 验证“同兵种、不同国家”路径是否隔离。

### 4.3 后续示范：法兰西皇家重骑兵

骑士与战马**分开制作**，再在 UE 组合。

**Horse 组件：** 马身、头部、四肢、马铠、马鞍、缰绳、Horse
Skeleton，以及马匹移动和受击动画。

**Rider 组件：**
头盔、躯干盔甲、手臂、腿部、披风、盾牌、剑或长枪、Humanoid
Skeleton，以及骑乘姿态和骑士动作动画。

UE5 中使用一个 Actor 组合两个 Skeletal Mesh
Component。骑士附着在马鞍挂点，武器和盾牌使用 Socket 挂接。

初始动画清单：

  类别   动画
  ------ --------------------------------------------
  马匹   Idle、Walk、Run/Gallop
  骑士   Mounted Idle、Mounted Walk、Mounted Gallop
  战斗   Sword Attack 或 Lance Attack
  反馈   Hit、Death

骑乘动作必须考虑骑士和马匹的同步。普通站立人形动画不能直接作为骑乘动画使用。

## 5. AI 3D 生成

先对 TRELLIS、Hunyuan3D 等候选方案做同输入对比，至少评估：

1.  几何完整性和结构比例
2.  多视角一致性
3.  纹理质量
4.  网格是否便于重拓扑和绑定
5.  生成耗时、显存占用
6.  模型权重和输出资产的商业许可

AI
生成结果应视为候选输入，而不是默认可直接进游戏。通常还需清理浮动碎片、修复法线和非流形、重拓扑或简化、UV、材质重建、权重修正和
LOD 生成。原始模型与处理后模型都应保留。

## 6. Blender 自动化规范

### 6.1 Worker 脚本

  脚本                     职责
  ------------------------ --------------------------
  `import_model.py`        导入生成模型
  `cleanup_mesh.py`        清理网格、法线和几何异常
  `retopology.py`          重拓扑或简化
  `uv_mapping.py`          UV 展开和检查
  `material_builder.py`    材质与贴图整理
  `rig_builder.py`         人形或马匹骨骼绑定
  `animation_builder.py`   动画导入、处理和检查
  `lod_builder.py`         生成多个 LOD
  `export_fbx.py`          按统一规范导出 FBX

每个脚本应接受配置文件，产生输出文件、日志和结构化报告。

### 6.2 标准骨架

至少建立两套可复用模板：

-   `Humanoid_Rig_V1`
-   `Horse_Rig_V1`

固定骨骼层级与命名、Rest/Bind Pose、坐标轴、单位比例、模型朝向、Root
Bone、Root Motion 策略、帧率、Socket 命名和权重规则。

同类单位尽量复用骨架和动画。不同体型可以通过 UE5 IK Retargeter
等方式适配，但必须验证动作和网格变形。

### 6.3 FBX 规范

统一单位、朝向、骨架和动画导出选项、文件命名和导出日志。UE5 的 FBX
导入流程存在版本兼容要求，应固定 Blender 导出设置，并在目标 UE5
版本中建立导入回归测试。

## 7. UE5 集成

UE5 自动化模块负责：

1.  导入骑士和战马 Skeletal Mesh。
2.  关联或创建 Skeleton。
3.  导入材质与贴图。
4.  创建或配置 Physics Asset。
5.  配置 Skeletal Mesh LOD。
6.  导入动画。
7.  创建骑士与战马组合 Actor / Blueprint。
8.  配置武器、盾牌和骑乘挂点。
9.  在测试关卡中验证并输出报告。

建议资源目录：

``` text
/Game/Units/Cavalry/FrenchRoyalKnight/
├── Meshes/
│   ├── SK_FrenchKnight
│   └── SK_FrenchWarhorse
├── Skeletons/
├── Materials/
├── Textures/
├── Animations/
│   ├── Knight/
│   └── Horse/
├── Physics/
└── Blueprints/
    └── BP_FrenchRoyalKnight
```

共享 Skeleton 和动画可放在公共资源目录，避免重复导入。

## 8. 数百单位性能设计

两种镜头使用同一套 3D 资产，但应根据镜头距离和屏幕尺寸调整
LOD、动画更新和可见性策略。

重点优化： - Skeletal Mesh LOD - Animation Sharing（适用时） - Animation
Budget Allocator - 远距离动画降频或简化 -
不可见单位减少不必要的动画更新 - 复用材质和贴图 -
控制骨骼数量、蒙皮成本和组件数量 - 必要时采用更轻量的远景表现

### LOD 起步参考

  资产     LOD0 初始三角面参考
  ------ ---------------------
  骑士             约 12k--20k
  战马              约 8k--12k

这些只是首轮测试起点，不是硬性规范。LOD1、LOD2
应结合实际屏幕尺寸和性能测试确定。

必须在目标硬件上测试 100、200、300、500
个单位，覆盖斜视角、自由旋转视角、移动、攻击、死亡和不同可见性情况。记录
CPU、GPU、Game Thread、Render
Thread、动画耗时、内存和显存。目标硬件、分辨率和帧率尚未确定，因此目前不能承诺具体
FPS。

## 9. QA 与验收

### Blender 阶段

-   模型非空，主要部件齐全
-   无严重破面、非流形和异常法线
-   尺寸、比例和朝向符合规范
-   UV 无严重重叠或越界
-   材质和贴图引用完整
-   骨骼层级符合模板
-   权重无明显错误
-   动画无明显穿插或抖动
-   LOD 生成且复杂度逐级下降
-   FBX 成功导出

### UE5 阶段

-   FBX 成功导入
-   Skeleton 正确
-   材质和贴图完整
-   Physics Asset 存在且合理
-   LOD 生效
-   动画可播放
-   骑士正确附着在战马上
-   武器和盾牌正确挂接
-   Actor 可在测试关卡运行
-   大规模单位性能测试达到项目目标

验收状态： - `REJECTED`：存在阻断问题，不得入库。 -
`ACCEPTED`：通过自动验收，可进入候选资产库。 -
`PUBLISHED`：按项目流程确认，成为正式资产版本。

自动 QA 不应只检查文件存在，还要检查模型结构、骨架、动画和 UE5
实际导入结果。艺术质量建议保留抽检机制。

## 10. 建议项目目录

当前仓库已落地 Phase 1 骨架（输出在 gitignore 的 `.build/asset_factory/`）：

``` text
tools/asset_factory/
├── README.md
├── nations.yaml
├── schemas/asset.schema.json
├── configs/
│   ├── france_swordsman.yaml
│   └── britain_swordsman.yaml
├── python/build_placeholder.py
├── blender/export_fbx.py
└── ue5/import_static_mesh.py
```

完整 Agent / 队列目录可在 Phase 6 再引入，避免过早搭服务端。

## 11. 分阶段实施计划

### Phase 1：打通 Blender → FBX → UE5

暂不接入 AI 3D 生成，先用占位模型验证基础链路： 1. 固定 Blender 版本。
2. 建立 Blender 后台脚本。 3. 占位模型导入、处理和保存 `.blend`。 4.
自动导出 FBX。 5. UE5 自动导入。 6. 输出成功/失败报告。

**验收：** 无需人工逐项点击即可完成 Blender 处理、FBX 导出和 UE5 导入。

### Phase 2：接入 AI 3D 生成

部署并比较候选模型；使用同一组骑士和战马参考图；记录质量、耗时、显存和许可；建立候选评分及抽检流程。

**验收：** 能自动生成、登记和比较候选模型。

### Phase 3：模型处理

完成网格清理、重拓扑/简化、UV、材质贴图、LOD 和自动报告。

**验收：** 产出符合项目规范、可导入 UE5 的模型。

### Phase 4：骨骼与动画

建立人形和马匹标准骨架；完成绑定、骑乘姿态、移动/攻击/受击/死亡动画；验证两套骨架同步。

**验收：** 骑士与战马可正确绑定、播放动画并导入 UE5。

### Phase 5：UE5 组装

自动导入模型、配置 Skeleton/Physics Asset/LOD、导入动画、创建组合
Actor/Blueprint、配置 Socket 和测试关卡。

**验收：** UE5 中可正确显示、播放动画和运行组合单位。

### Phase 6：全自动编排

接入任务队列、Agent、版本库、失败重试、自动 QA
和性能测试，生成完整生产报告。

**验收：** 从需求输入到 UE5
资产候选入库可自动执行，并保留版本和质量记录。

## 12. 配置与接口建议

示例配置：

``` yaml
asset:
  id: french_royal_knight
  display_name: French Royal Knight
  category: cavalry
  style_reference: aoe2_de_style_inspired

parts:
  - id: rider
    type: humanoid
    rig_template: Humanoid_Rig_V1
  - id: horse
    type: horse
    rig_template: Horse_Rig_V1

generation:
  candidates: 3
  preserve_original: true

blender:
  background: true
  save_blend: true
  export_format: fbx

ue5:
  import_skeletal_mesh: true
  create_physics_asset: true
  create_lods: true

qa:
  require_mesh_check: true
  require_rig_check: true
  require_animation_check: true
  require_ue_import_check: true
```

建议 API： - `POST /api/assets`：创建资产生产任务 -
`GET /api/tasks/{task_id}`：查询任务状态 -
`POST /api/tasks/{task_id}/retry`：重试失败阶段 -
`GET /api/assets/{asset_id}/versions`：查询资产版本 -
`GET /api/assets/{asset_id}/reports`：查询质量报告 -
`POST /api/assets/{asset_id}/publish`：发布通过验收的版本

正式开发时还需补充请求/响应 JSON Schema、鉴权、错误码、超时和幂等规则。

## 13. 风险与待确认事项

主要风险： 1. AI 网格质量不稳定，可能需要重拓扑和人工抽检。 2.
自动骨骼绑定并非对所有模型都可靠。 3.
骑士和战马是两套骨架，需要专门处理骑乘动画同步。 4.
数百单位性能必须在目标硬件实测。 5. Blender FBX 导出与 UE5
导入需要固定版本并回归测试。 6. AI
模型权重、数据和生成资产的商业许可需要核查。 7. 自动 QA
无法完全替代艺术质量审核。

待确认参数： - UE5 具体小版本 - Windows 或 Linux 运行环境 -
CPU、GPU、显存和系统内存 - 游戏最低目标硬件 - 目标分辨率和帧率 -
最终贴图规格和美术标准 - 是否允许最终人工审核 - AI
生成模型采用本地部署还是云端服务

## 14. 第一阶段开工顺序

不要一开始就开发完整 Agent 系统。仓库内已按此顺序落地 Phase 1 骨架（见
`tools/asset_factory/`）：

1.  固定 UE 5.8；Blender 可选（有则导出 FBX，无则先用 OBJ 占位）。
2.  建立**分国家**配置与法兰西剑士占位模型（纯 Python 可重复生成）。
3.  Blender 后台脚本：OBJ → `.blend` / FBX。
4.  UE Editor Python：导入静态网格到 `/Game/Units/{Nation}/{Unit}`。
5.  用第二个国家的同名兵种（如 `britain_swordsman`）确认路径与配色隔离。
6.  链路稳定后：换灰盒外观 → 标准 Humanoid 骨架与动画 → 再做骑乘双骨架。
7.  最后才接 AI 3D 生成与完整 Agent / 队列。

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\Scripts\AssetFactory.ps1 -Asset france_swordsman -Rig -ImportUe
powershell -NoProfile -ExecutionPolicy Bypass -File .\Scripts\AssetFactory.ps1 -Asset britain_swordsman -Rig -ImportUe
```

已导入内容：各国 `SK_*_swordsman`、共享骨架命名 `Humanoid_Rig_V1` 导出的 Idle/Walk/Attack（`Anim/AS_*`）。对局中友好剑士优先播骨骼动画；缺失时回退静态网格再回退 graybox。`Empire.VisualNation` 默认 `France`。

**第一阶段完成标准：** 占位 mesh → Blender 骨骼 FBX → UE Skeletal Mesh/动画导入 → 游戏内可播放 Idle/Walk/Attack。

## 15. 总结

建议建设独立的 AI 3D 游戏资产工厂，而不是依赖人工在 Blender
中反复操作的单次建模流程。

核心路线：

**分国家需求 → AI 生成候选模型 → Blender Python 自动处理 → 标准骨架与动画
→ FBX 导出 → UE5 自动导入组装 → QA 验收 → 资产版本入库。**

优先打通步兵占位管线并保证国家间资产隔离，再扩展到骑乘双骨架与 AI
生成。面向数百单位场景，共享 Skeleton、LOD 与动画预算必须纳入生产标准。
