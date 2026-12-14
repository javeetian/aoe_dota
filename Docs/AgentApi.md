# 帝国dota：本机 Agent API

给外部 AI / 脚本提供与真人相同的席位控制面：观察对局状态，再发选席、准备、训练、研究、移动、采集、建造、攻击等意图。权威校验仍走现有 `ServerSubmitCommand` / `ServerIssueWorldOrder`，不会绕过归属和资源规则。

## 启动

只在命令行带上端口时才会监听（默认绑 `localhost`）：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\Scripts\Prototype.ps1 Play -ApiPort 8787
# 可选口令
powershell -NoProfile -ExecutionPolicy Bypass -File .\Scripts\Prototype.ps1 Menu -ApiPort 8787 -ApiToken secret
```

等价参数：`-EmpireApiPort=8787`、`-EmpireApiToken=secret`。

日志出现 `Empire Agent API listening on http://127.0.0.1:<port>/v1` 即就绪。带 token 时请求加 `Authorization: Bearer <token>` 或 `X-Empire-Api-Token: <token>`。

## 接口

| 方法 | 路径 | 作用 |
|------|------|------|
| GET | `/v1/health` | 探活与本地 `playerId` |
| GET | `/v1/state` | 快照 + 场上 `pieces`（格点、血量、载货）+ 队伍信号 |
| POST | `/v1/command` | 规则指令：选席 / 准备 / 训练 / 研究 |
| POST | `/v1/order` | 世界指令：移动 / 采集 / 交货 / 建造 / 攻击 / 护卫 |
| POST | `/v1/rally` | 集结标记 |
| POST | `/v1/session` | 开训练房 / 开 LAN 房 / 加入 / 重连 / 回主菜单 / 回房 |

### 命令示例

```json
{"kind":"ChooseLoadout","seat":"Barracks"}
{"kind":"ChooseNation","nation":"France"}
{"kind":"SetReady","ready":true}
{"kind":"Train","troop":"Swordsman","buildingId":5}
{"kind":"Research","upgrade":"CarryCapacity","buildingId":1}
```

### 世界指令示例

```json
{"action":"Move","unitIds":[2],"cell":{"x":-8,"y":1}}
{"action":"Gather","unitIds":[2],"cell":{"x":-8,"y":-4}}
{"action":"Construct","unitIds":[2],"cell":{"x":-8,"y":1},"facility":"Barracks"}
{"action":"Attack","unitIds":[3],"targetId":20}
{"action":"Escort","unitIds":[4],"targetId":2}
{"action":"Deliver","unitIds":[2],"targetId":1}
```

`Move` 需要 `cell`。其它动作用 `targetId`（规则实体 ID）或 `cell` 定位场上目标。

### 会话示例

```json
{"action":"hostTraining"}
{"action":"hostLan"}
{"action":"join","host":"127.0.0.1","port":7777}
{"action":"leave"}
{"action":"return"}
```

## Python 客户端

仓库自带标准库客户端，无额外依赖：

```powershell
python .\Scripts\agent_api.py --base http://127.0.0.1:8787 health
python .\Scripts\agent_api.py state
python .\Scripts\agent_api.py choose Barracks
python .\Scripts\agent_api.py nation France
python .\Scripts\agent_api.py ready
python .\Scripts\agent_api.py gather 2 -8 -4
```

也可 `from agent_api import EmpireAgent` 在自己的策略循环里轮询 `state()` 再下发 `command` / `order`。

## 注意

- 面向本机自动化；不要把端口暴露到公网。
- 本机听服 / 单人训练上，指令结果通常同步返回；纯客户端进程可能先看到 `queued: true`，以随后的 `/v1/state` 为准。
- Shipping 包同样可用：启动 EXE 时附加相同 `-EmpireApiPort=` 参数。
