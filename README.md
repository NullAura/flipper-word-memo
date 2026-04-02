# Word Memo for Flipper Zero

一个运行在 Flipper Zero 上的背单词外部应用。

当前版本已经内置 3 套考试词库：

- `CET-6`
- `Kaoyan`
- `IELTS`

启动后先进入词库菜单，按 `Up/Down` 选择，按 `OK` 打开。

进入学习页后：

- `OK`: 显示 / 隐藏释义
- `Left/Right`: 上一个 / 下一个
- `Up/Down`: 标记为 `Known` / `Again`
- `Back`: 返回词库菜单
- 长按 `Back`: 退出 app

## 目录

- `application.fam`: Flipper app manifest
- `word_memo.c`: 主程序，包含词库菜单和学习界面
- `word_memo_zh_font.c/.h`: 中文点阵字库与绘制逻辑
- `files/dicts/*.txt`: 打包进 `.fap` 的考试词库
- `tools/import_exam_dicts.py`: 从外部 JSON 词典转换为 Flipper 可读格式
- `tools/generate_zh_font.py`: 根据字符集生成中文字库
- `tools/word_memo_zh_charset.txt`: 当前 bundled 词库需要的汉字集合

## 当前内置词库

- `files/dicts/cet6.txt`: 2345 词
- `files/dicts/kaoyan.txt`: 3728 词
- `files/dicts/ielts.txt`: 3575 词

词条格式统一为：

```text
word|meaning
```

其中 `meaning` 是为 Flipper 小屏幕裁剪过的简短中文释义。

## 构建与安装

```bash
ufbt
ufbt launch
```

`application.fam` 里启用了 `fap_file_assets="files"`，所以构建时会把 `files/dicts` 一起打进最终的 `.fap`。

## 固件兼容

如果你的 Flipper 跑的是较旧的固件 API，直接用最新 `ufbt` 构建出来的 `.fap` 可能会因为 API 版本过新而无法加载。

例如这台设备当前是：

- 固件：`Momentum mntm-009`
- API：`79.2`

而当前默认 `ufbt` SDK 构建出的 app 是：

- API：`87.1`

这种情况下需要用和设备固件匹配的源码树重新编译。我已经把这个流程做成脚本：

```bash
chmod +x tools/build_momentum_compat.sh
tools/build_momentum_compat.sh
```

如果你要直接编译并推送到设备：

```bash
tools/build_momentum_compat.sh launch
```

默认脚本会按 `Momentum-Firmware` 的 `mntm-009` 标签构建，并把兼容产物输出到：

```text
dist/mntm-009/word_memo.fap
```

如果以后你的设备固件升级了，可以通过环境变量切换标签：

```bash
MOMENTUM_FW_TAG=mntm-010 tools/build_momentum_compat.sh
```

## 导入更多词库

当前导入脚本默认读取 Qwerty Learner 的词典 JSON：

- `CET6_T.json`
- `KaoYan_3_T.json`
- `IELTS_3_T.json`

如果你已经把源仓库放到 `/tmp/qwerty-learner`，可以直接执行：

```bash
source .venv-ufbt/bin/activate
python3 tools/import_exam_dicts.py \
  --source-dir /tmp/qwerty-learner/public/dicts \
  --output-dir files/dicts \
  --charset-output tools/word_memo_zh_charset.txt
```

脚本会做两件事：

1. 生成 `files/dicts/*.txt`
2. 自动汇总这些词库里用到的中文字符，更新 `tools/word_memo_zh_charset.txt`

然后重新生成字库并构建：

```bash
source .venv-ufbt/bin/activate
python3 tools/generate_zh_font.py \
  --font /path/to/your-chinese-font.otf \
  --charset tools/word_memo_zh_charset.txt \
  --output word_memo_zh_font.c \
  --source-name "Your Chinese Font"
ufbt
```

## 中文字库说明

当前 `word_memo_zh_font.c` 是一个子集字库，不是全量中文。现在它已经覆盖这 3 套内置考试词库里出现的汉字。

如果你后面加入新的词库，只要新词库里出现了当前子集没有的字，就要重新跑一次字库生成。
