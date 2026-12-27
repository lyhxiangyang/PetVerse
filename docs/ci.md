# 桌面检查

[Desktop checks](https://github.com/lyhxiangyang/PetVerse/actions/workflows/checks.yml) 使用 GitHub 标准托管运行器和只读仓库权限。日常检查不打包、不上传分发文件，也不创建 Release。正式版本见 [GitHub Releases](https://github.com/lyhxiangyang/PetVerse/releases)。

分支推送（包括合并到 `master`）在 `macos-15` 和 `windows-2025` 上分别执行 `npm ci`、`npm run build` 和 `npm test`，并检查各自的原生自测报告。Windows 使用 x64 VS 开发者环境。两个平台均使用 Node.js 24 和 Rust 1.86.0。

公开 PR 的合并预览和标签只做轻量素材检查。删除引用及内部预留分支 `petverse-release-reservation` 不运行原生检查。PR 或标签检查不能替代 `master` 最新提交的双端验收。
