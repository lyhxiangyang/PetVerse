# 第三方组件与许可

[PetVerse 专有许可](LICENSE)只适用于项目权利人有权许可的内容。下列组件按各自的许可或公有领域声明提供。PetVerse 的收费授权要求不适用于他人独立使用这些第三方组件。

## 官方试玩包和 GitHub Actions 构建

以下为各版本共用的组件。Windows 的 GitHub Actions 构建使用 MSVC。仅 v0.1.0 在 GitHub Releases 首发的 Windows 试玩包使用 [LLVM-MinGW](https://github.com/mstorsjo/llvm-mingw) 和 [MinGW-w64](https://www.mingw-w64.org/) 相关运行时，LLVM 项目采用 Apache-2.0 加 LLVM 例外，MinGW-w64 各部分按首发包随附的运行时声明执行。

| 组成 | 原有条款与说明 |
| --- | --- |
| [Rust 标准库](https://www.rust-lang.org/policies/licenses) 1.86.0 | MIT 或 Apache-2.0，所含其他组件另见随附声明 |
| [SQLite](https://sqlite.org/copyright.html) | 内嵌 SQLite 源码按其公有领域声明使用。Rust 封装单独遵循各自许可 |
| rusqlite、libsqlite3-sys、zmij、generic-array | MIT |
| memchr | 采用其提供的 MIT 许可，原项目也提供 Unlicense 选项 |
| foldhash | Zlib |
| bitflags、block-buffer、cfg-if、cpufeatures、crypto-common、digest、fallible-iterator、fallible-streaming-iterator、getrandom、hashbrown、hashlink、itoa、serde_core、serde_json、sha2、smallvec、typenum、uuid、libc（仅 macOS） | 采用其提供的 MIT 许可，原项目也提供 Apache-2.0 选项 |

Rust 依赖版本见 [Cargo.lock](Cargo.lock)。官方试玩包内的 `ThirdPartyNotices` 目录附有相应平台的依赖许可、版权声明和 Rust 标准库声明。macOS 应用内另存于 `Contents/Resources/Legal`。

## 开发依赖

version_check 用于构建期版本检测，采用 MIT 许可，原项目也提供 Apache-2.0 选项。Nx 和其他构建、测试工具仅用于开发，不随桌宠应用提供。其版本和许可信息见 [package-lock.json](package-lock.json)、[Cargo.lock](Cargo.lock) 与上游发行包。操作系统组件遵循各自条款。
