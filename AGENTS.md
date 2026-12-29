# AGENTS.md

本规则适用于整个仓库。按当前任务阅读对应规范。

| 当前任务 | 阅读 |
| --- | --- |
| 新建或移动固件文件 | [固件文件存放规则](Doc/agent/architecture.md) |
| 创建分支、提交、推送、发起或合并 PR | [Git 工作流](Doc/agent/git.md) |
| 新增功能、修复缺陷或其他实质性变更 | [变更文档规范](Doc/agent/changes.md) |

## 需求澄清

先从用户已提供的信息、相关代码和文档中确认目标、改动范围、预期行为和验收条件。已有信息足以实施时，直接推进。

如果仍有会影响实现或验收的关键问题，直接读取并使用仓库内置的 [Superpowers brainstorming](skills/superpowers/skills/brainstorming/SKILL.md)。优先向用户提出最影响结果的问题，并说明答案会改变什么。依赖该决定的改动，在用户确认后再实施。

按 [变更文档规范](Doc/agent/changes.md) 记录已确认的范围和验收条件。提交、推送和发起 PR 按 [Git 工作流](Doc/agent/git.md) 执行。
