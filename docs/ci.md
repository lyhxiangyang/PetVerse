# 下载最新桌面试玩包

1. 登录 GitHub，打开 [PetVerse 的 Desktop builds](https://github.com/lyhxiangyang/PetVerse/actions/workflows/desktop.yml)，按分支选择最近一次成功的运行。需要稳定版本时可前往 [Releases](https://github.com/lyhxiangyang/PetVerse/releases)。
2. 在运行摘要的 **Artifacts** 中下载对应的 ZIP。文件名末尾是提交 SHA 的前八位。构建产物保留 14 天，过期后可由维护者重新运行工作流。
3. 将下载文件的 SHA-256 与运行摘要中的值比对。macOS 可用 `shasum -a 256 文件名.zip`，Windows PowerShell 可用 `Get-FileHash 文件名.zip -Algorithm SHA256`。

| 文件 | 解压后运行 |
| --- | --- |
| `PetVerse-macOS-arm64-<提交>.zip` | 在 Apple Silicon 的 macOS 14+ 上打开 `PetVerse.app`。应用仅作本地临时签名，未公证。 |
| `PetVerse-Windows-x64-<提交>.zip` | 在 Windows x64 上完整解压后运行 `PetVerse.exe`，同目录保留 `pet_core.dll` 和 `starmoon/`。 |

两端均随附 [项目许可](../LICENSE)、[第三方声明](../THIRD_PARTY_NOTICES.md) 和 `ThirdPartyNotices/`。仅限个人非商业试玩官方原版。

## 维护者说明

[工作流](../.github/workflows/desktop.yml) 仅在公开仓库运行。所有分支和标签的推送均触发构建，删除引用除外。也可在 Actions 中选择 **Run workflow**，或在已有运行中使用 **Re-run jobs**。工作流不创建 Release。

两台 GitHub 标准托管运行器 `macos-15` 和 `windows-2025` 并行执行 `npm ci`、`npm run build` 和 `npm test`，使用 Node.js 24、Rust 1.86.0 及本机编译器。Windows 在 x64 VS 开发者环境执行构建和测试。两端均运行原生隐藏窗口自测，只使用临时档案。

测试通过后，[打包脚本](../tools/package-desktop.py) 从本机构建、Rust 工具链和 Cargo 已锁定的运行时依赖中收集文件，重新临时签名 macOS 应用，校验解压结果并运行包内应用的自测。工作流直接上传此 ZIP，并比对上传前后的 SHA-256。
