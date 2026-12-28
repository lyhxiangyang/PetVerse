# 双端原生自测证据

在项目根目录使用项目指定的 Node 版本。两条命令都只读项目清单，各自检查不同来源的证据。

- `node --test tools/tests/check-native-report.test.mjs` 在独立临时目录生成两端的虚构报告和图片，逐项删改后验证拒绝原因。测试结束自动清理，完全不启动桌宠。
- `node tools/check-native-report.mjs` 读取当前原生平台已有的默认自测结果及两组 `test.grid` 回放。macOS 读取 `dist/mac-selftest/results.json`，Windows 要求 `dist/windows-test/*/report.json` 只有一份。外包回放位于 `dist/pack-test/a` 和 `dist/pack-test/b`，继续使用无主动配置的旧清单。

## 星月 0.8.0

校验器从正式包核对 B01–B36、六款示例、16 个邀请及答语片段。两端默认报告的 `proactive` 必须有实测的 `variants`、`lines`、`invitations`，并逐项通过以下检查。

| 场景 | 要求 |
| --- | --- |
| 默认、设置示例、焦点与双击回复 | `default_off`、`preview_clean`、`focus_kept`、`manual_untouched` 均为布尔真 |
| 阅读、中断、重开、答复、撤权与隐藏 | `paused_reading`、`interrupted`、`cooldown_reopened`、`reply_once`、`signals_revoked`、`hidden_clean` 均为布尔真 |
| 合成空闲信号 | 未授权的 `disabled_idle_reads` 等于 0，正向对照 `idle_reads` 为正整数 |
| 实际展示时长 | `durations_ms` 依次为 6000、15000 |
| 两次完整无人回应的邀请之间插入普通句，重开后再互动 | `unanswered` 依次为 1、1、2、0，`intervals_ms` 依次为 3600000、10800000、3600000 |

报告旁的 `proactive/` 必须有 `cloud.png`、`ears.png`、`night.png`、`note.png`、`burst.png`、`mist.png`、实际肯定后的 `accept.png` 和设置入口的 `preview.png`。`proactive/lines/` 仅放 36 张主句与 16 张真实短答，例如 `B07.png` 与 `B07-yes.png`。缩放、窄屏、暗底和倒尾等专项图另放子目录。Windows 根目录仍为 33 张图，系统 SQLite 升级结果 `upgraded` 必须为布尔真。

Windows 默认报告最后检查 `upgraded`。这样能在原始报告上完成其余字段与图像检查。Wine 回放若缺少系统 SQLite 升级证据，完整验收仍会失败，不能据此认定原生 Windows 通过。

工具解码 PNG，检查尺寸、透明边角、轮廓、对比度和可见像素差异。主题代表图允许与本款主句相同，猫耳、手账、漫画须选邀请。肯定图允许复用对应的逐句短答，示例必须能与正式图区分。

当宿主同时提供 `proactive/geometry.json`（macOS）或 `proactive/layout.json`（Windows），工具会将每张图的实测大小和控件位置按比例映射到 PNG。邀请的肯定键在左，稍后键在右，单句和短答只有关闭键。工具会拒绝越界、重叠、按钮内部透明或没有可见内容的证据。逐句文字、断行、按钮命中和真实交互顺序仍需结合原生控件断言和实图复核。合成报告只检验校验器本身，不能充作原生回放。

首轮只有主动图时，可导入 `checkProactiveImages(directory, mac)`，传入 `proactive/` 目录和平台标记（macOS 为 `true`，Windows 为 `false`）。这只验主动图。完整检查还会比对原有双击气泡，验收报告、根目录图和两份旧包回放。
