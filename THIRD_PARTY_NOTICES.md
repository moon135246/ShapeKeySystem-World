# 第三方署名与来源

World ShapeKeySystem · ShapeKeySystem-World

Copyright (c) 2026 明月别枝(moon)

项目原创代码和文档采用 GPL-3.0-only（仅限 GNU GPL 第 3 版）。仓库根目录的 `LICENSE` 与安装目录的 `LICENSE.txt` 内容相同。下列组件和兼容数据保留各自许可。表中的 MIT 许可仅说明所用版本的授权。

## 随插件构建或分发的组件

| 组件 | 用途 | 许可与随附文件 |
| --- | --- | --- |
| [SafetyHook v0.7.0](https://github.com/cursey/safetyhook/releases/tag/v0.7.0) | 本机渲染接入 | Boost Software License 1.0 · [原文](licenses/LICENSE.SafetyHook) |
| [Zydis v4.1.0](https://github.com/zyantific/zydis/releases/tag/v4.1.0) | SafetyHook 依赖 | MIT · [原文](licenses/LICENSE.Zydis) |
| [Zycore](https://github.com/zyantific/zycore-c) 及合并源中的附带声明 | Zydis 依赖 | [内含声明](licenses/LICENSE.Zycore-Zydis-embedded) |
| [ArmorVariantManager-World](https://github.com/moon135246/ArmorVariantManager-World) | 套装名称索引、角色识别和本机显隐数据兼容 | MIT · [原文](licenses/LICENSE.WorldDiff) |
| [World Makeover](https://github.com/moon135246/WorldMakeover) 1.0.6 | NPC 简体中文名称索引，依据《世界》Steam 421810 的 `common/text/chr_names_chS.gmd`，与外观管理器的 `NpcNames.inc` 同源 | 索引代码沿用原有 [MIT 许可](https://github.com/moon135246/WorldMakeover/blob/4ff6ed3cc2e6b3b3847a76f216e0fde9bf25db8e/LICENSE)，游戏名词归原权利人所有 |
| [World Plugin Hub](https://github.com/moon135246/WorldPluginHub) SDK v1 | 可选的原生子页面注册接口和语言扩展 v1 | MIT · [原文](licenses/LICENSE.WorldPluginHub) |

SafetyHook 使用发行版合并源码，Zydis 采用 4.1.0 合并源码。下载地址、提交号与文件摘要保存在仓库的 `third_party/SafetyHook/dependency-lock.json`。Hub 只使用 SDK 头文件，不附带平台程序。

## 中文译名库

[Dimcirui / ShapeKeySystem 的 labels.json](https://github.com/Dimcirui/ShapeKeySystem/blob/6fdef5b64a10440d44c252b371f9c9344ded4588/reframework/data/ShapeKeySystem/builtin/labels.json) 由谛听（Dimcirui）及该项目贡献者提供。经原作者同意，《世界》版复用原表，保存在仓库的 `assets/labels.json`，构建时嵌入 DLL。该数据保留原权利归属，不适用本项目的 GPL-3.0-only 许可。本次授权仅用于这里的中文译名库，仓库和公开安装包不附带上游面捕脚本或动画录制文件。

## 表情方案和兼容设计

- 感谢 [Dimcirui / ShapeKeySystem](https://github.com/Dimcirui/ShapeKeySystem) 的谛听（Dimcirui）、MK（MonkeySama）、Funnyguysmz、Kevin、Motoka、Moon。角色键名、别名与表情映射参考该项目的[角色方案](https://github.com/Dimcirui/ShapeKeySystem/tree/6fdef5b64a10440d44c252b371f9c9344ded4588/reframework/data/ShapeKeySystem/builtin)。世界版将适配关系整理为本地映射表，基于 MT Framework 的实际关节与姿态驱动。未附带 REFramework、上游 Lua 插件或角色模型。
- 自适应表情修正参考了 [Dimcirui / ShapeKeySystem 1.32.0](https://github.com/Dimcirui/ShapeKeySystem/tree/v1.32.0) 的[眼睑配对和面部接触检测思路](https://github.com/Dimcirui/ShapeKeySystem/commit/7a61d95)。世界版通过 MOD3、MHWKEYS 和本地表情绑定独立实现，未引入上游原生代码或脚本。
- 感谢 [Monkeysama / ArmorVariantManager](https://github.com/Monkeysama/ArmorVariantManager) 的全身预览与交互设计思路。世界版使用自己的预览窗口和渲染实现。
- World Makeover（外观管理器）用于可选的 NPC 外观替换联动。它与差分管理器、World Plugin Hub、Stracker's Loader 均需按需另装。

## 资源说明

界面线稿和说明用图用于本插件展示。角色、游戏、外观 MOD、商标和各项目名称归各自权利人所有。角色方案只描述如何与已有模型配合，不包含对应模型或其使用授权。安装包不提供游戏模型、材质、游戏着色器包、存档或玩家配置。

项目主页　[ShapeKeySystem-World](https://github.com/moon135246/ShapeKeySystem-World)
