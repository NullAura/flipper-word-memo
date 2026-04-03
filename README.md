# Word Memo

`Word Memo` 是一个运行在 Flipper Zero 上的英语单词记忆外部应用，内置考试词库，并针对小屏幕做了中文释义显示优化。

## Features

- 内置 `CET-6`、`Kaoyan`、`IELTS` 3 套词库，开箱即用。
- 词库采用分批索引，打开大词库时界面仍然保持响应。
- 中文释义使用仓库自带的子集字库渲染，超出屏幕宽度时会自动截断。
- 学习页支持显示/隐藏释义、前后切词，以及 `Known` / `Again` 两种记忆标记。
- 词库资源通过 `fap_file_assets="files"` 打包进最终 `.fap`，无需额外拷贝数据文件。

## Bundled Dictionaries

当前仓库内置的词库如下：

| Dictionary | Entries | File |
| --- | ---: | --- |
| `CET-6` | 2973 | `files/dicts/cet6.txt` |
| `Kaoyan` | 5057 | `files/dicts/kaoyan.txt` |
| `IELTS` | 5275 | `files/dicts/ielts.txt` |

词条格式统一为：

```text
word|meaning
```

其中 `meaning` 是适配 Flipper Zero 小屏幕的简短中文释义。

## Controls

- 词库菜单：`Up/Down` 选择词库，`OK` 打开。
- 学习页面：`OK` 显示或隐藏释义。
- 学习页面：`Left/Right` 切换上一个或下一个单词。
- 学习页面：`Up/Down` 标记为 `Known` 或 `Again`。
- `Back` 返回词库菜单。
- 长按 `Back` 退出应用。

## Project Layout

- `application.fam`: Flipper 应用清单。
- `word_memo.c`: 主程序，包含词库菜单、学习页和词库索引逻辑。
- `word_memo_zh_font.c` / `word_memo_zh_font.h`: 中文与扩展字符子集字库，以及绘制/截断逻辑。
- `files/dicts/*.txt`: 打包进 `.fap` 的词库资源。
- `tools/import_exam_dicts.py`: 将外部词典 JSON 转成应用可读格式。
- `tools/generate_zh_font.py`: 根据字符集生成子集字库。
- `tools/build_momentum_compat.sh`: 针对旧版 Momentum 固件的兼容构建脚本。
- `tools/word_memo_zh_charset.txt`: 当前内置词库所需字符集合。

## Build

常规构建：

```bash
ufbt
```

构建并直接推送到已连接设备：

```bash
ufbt launch
```

## Firmware Compatibility

如果你的 Flipper Zero 固件 API 比当前 `ufbt` SDK 目标版本更旧，直接构建出的 `.fap` 可能无法加载。仓库内提供了一个兼容构建脚本，用来按指定的 `Momentum-Firmware` 标签重新编译。

默认构建：

```bash
chmod +x tools/build_momentum_compat.sh
tools/build_momentum_compat.sh
```

构建并推送到设备：

```bash
tools/build_momentum_compat.sh launch
```

默认兼容产物输出到：

```text
dist/mntm-009/word_memo.fap
```

如果你的设备固件升级了，可以通过环境变量切换目标标签：

```bash
MOMENTUM_FW_TAG=mntm-010 tools/build_momentum_compat.sh
```

## Regenerating Dictionaries

当前导入脚本默认读取 Qwerty Learner 的词典 JSON，例如：

- `CET6_T.json`
- `KaoYan_3_T.json`
- `IELTS_3_T.json`

如果你已经把源仓库放到 `/tmp/qwerty-learner`，可以执行：

```bash
source .venv-ufbt/bin/activate
python3 tools/import_exam_dicts.py \
  --source-dir /tmp/qwerty-learner/public/dicts \
  --output-dir files/dicts \
  --charset-output tools/word_memo_zh_charset.txt
```

这一步会：

1. 重新生成 `files/dicts/*.txt`
2. 自动更新 `tools/word_memo_zh_charset.txt`

## Regenerating Font Assets

词库更新后，如果出现新的中文、音标或标点字符，需要重新生成子集字库：

```bash
source .venv-ufbt/bin/activate
python3 tools/generate_zh_font.py \
  --font /path/to/your-chinese-font.otf \
  --charset tools/word_memo_zh_charset.txt \
  --output word_memo_zh_font.c \
  --source-name "Your Chinese Font"
```

完成后再重新构建：

```bash
ufbt
```

## Notes

- `word_memo_zh_font.c` 是根据当前内置词库裁剪出来的子集字库，不是全量中文字体。
- 如果你新增词库或替换释义内容，只要引入了新的非 ASCII 字符，就应该重新生成字库。
- 当前词库数据处理流程基于 Qwerty Learner 的词典资源做适配。
