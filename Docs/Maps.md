# 地图系统与玩家 Map Mod

对局仍进空白 `Entry` 关卡；棋盘由 **JSON 地图配方** 在运行时生成。玩家可在不重新编译的情况下自制地图。

## 选图

主菜单可选已发现的地图。开房 URL 也可带：

```text
EmpireMap=twin_fords
```

与现有 `EmpirePlayers` / `EmpireScenario` 并列（本项目用 `?` 连接选项）。

## 搜索路径（后写覆盖同名 id）

1. 内置 `stonepass`（代码兜底）
2. `Content/Maps/*.json`（官方/随包）
3. `Saved/Mods/Maps/*.json`（本机存档旁）
4. `Mods/Maps/*.json`（工程或打包目录旁，推荐玩家放这里）

文件名以 `_` 开头的 JSON 会被忽略（草稿/模板）。

## 最小字段

| 字段 | 说明 |
|------|------|
| `id` | 唯一 id，URL / 菜单用 |
| `displayName` | 菜单显示名 |
| `farmSpawns` | 至少 1 个农民出生格 |
| `plots` | 至少 1 个建造空地 |
| `home` / `enemy` / `outpost` | 友方主堡、敌方主堡、前哨格 |

可选：`ridge`（山脊阻挡格；省略则沿用 Stonepass 默认脊）、`blocked`、`resources`、`garrison`、`garrisonFiveSeat`、`scenario.rapid` / `scenario.fiveSeat`、`author`。

**V1 网格固定**半宽 13、半高 8（27×17 格）。超出此尺寸的地图会被拒绝。

## 示例

- 官方：`Content/Maps/stonepass.json`
- 社区示例：`Mods/Maps/twin_fords.json`

复制 `twin_fords.json`，改 `id` / `displayName` 与坐标后放回 `Mods/Maps/`，重启或回主菜单后再开房即可看到。

## 注意

- 地图只改布局与场景参数，不改兵种规则。
- 联机时由房主所选地图决定；客户端不必自带同名 mod（权威端生成棋盘）。
- 不要导入其它商业游戏的关卡资源；只发布你自己写的 JSON 配方。
