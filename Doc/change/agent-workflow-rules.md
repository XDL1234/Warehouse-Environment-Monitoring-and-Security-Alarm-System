# 仓库协作规则与内置 Superpowers

## WHY

需要为 Codex 和 Claude Code 提供统一的仓库规则，明确提交说明、PR 基线检查、变更文档归档、固件文件存放位置和需求澄清流程。

## WHAT

- 以 [AGENTS.md](../../AGENTS.md) 为规则入口，由 [CLAUDE.md](../../CLAUDE.md) 导入。
- 在 `Doc/agent/` 维护 [Git 工作流](../agent/git.md)、[变更文档规范](../agent/changes.md) 和 [固件文件存放规则](../agent/architecture.md)。
- 内置完整的 [Superpowers v7.1.0](https://github.com/obra/superpowers/releases/tag/v7.1.0)。关键需求存在歧义时，可直接读取仓库中的 `brainstorming` Skill。

## TEST

- 检查了规则文档的相对链接和 Claude Code 的 `@AGENTS.md` 导入路径。
- 用 SHA-256 逐一核对了 Superpowers 的 239 个文件，均与上游发布版本一致。
- 本次变更涉及协作规则及工具资料，未运行 Keil 构建或实板测试。
