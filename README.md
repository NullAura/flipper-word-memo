# Word Memo · Flipper Zero 背单词

**[下载安装和词典导入工具](https://github.com/NullAura/flipper-word-memo/releases/latest/download/Word-Memo.html)**　·　[下载离线 ZIP](https://github.com/NullAura/flipper-word-memo/releases/download/v2.2.0/Word-Memo-2.2.0.zip)　·　[全部发行文件](https://github.com/NullAura/flipper-word-memo/releases/latest)

**打开应用，按 OK 就能开始背英语四级。** 按 ↓ 选「英语六级」，也可以导入自己的词表。按 **OK** 看释义，按 **↓** 收进生词本。长按 **OK** 选「复习生词」就能专练刚才没记住的词。

| 选择词库 | 回忆单词 | 查看释义 |
|:---:|:---:|:---:|
| ![词库菜单](docs/library.png) | ![单词卡](docs/question.png) | ![两行中文释义](docs/answer.png) |

上图来自 Flipper Zero 的 128 × 64 屏幕。词库页为 v2.2，单词卡和释义页沿用 v2.0 截图，设备固件为 Momentum MNTM-009CN（API 79.2）。

## 快速安装 · Windows、macOS、Linux

1. 下载 [Word-Memo.html](https://github.com/NullAura/flipper-word-memo/releases/latest/download/Word-Memo.html)，用桌面版 Chrome 或 Edge 打开。一个文件已包含安装包和词典工具，可离线使用，无需安装 Python 或 uFBT。
2. 用 USB 数据线连接 Flipper Zero，确认已插入 SD 卡。退出设备当前应用，关闭电脑上的 qFlipper 和其他占用串口的程序。
3. 点 **连接并安装**，在弹窗中选择 Flipper Zero。看到成功提示后，在设备上打开 **Apps → Tools → Word Memo**。首次启动会解包字体和词库，可能需要几十秒，请等待词库列表出现。

[![离线安装页，点击页面中的设备可放大真机画面](docs/installer.png)](https://github.com/NullAura/flipper-word-memo/releases/latest/download/Word-Memo.html)

点页面上的 **查看真机画面**，可以放大查看单词、长短释义和词库列表。机身示意图按 [Flipper Devices 的外壳图纸](https://github.com/flipperdevices/flipperzero-3d-models/blob/master/flipper-zero/body-2d/flipper-zero-body-2d.dxf) 绘制。

安装器识别设备 API，拒绝写入不匹配的应用。已经装有相同文件时跳过传输，升级时会先备份原应用到同一目录并校验。安装不会刷固件。请在传输和校验完成前保持 USB 连接。如果浏览器不支持 Web Serial、串口权限受限或设备无法识别，请使用下方手动安装方式。

### 手动安装和固件选择

打开离线工具的「手动安装」，或从 [ZIP](https://github.com/NullAura/flipper-word-memo/releases/download/v2.2.0/Word-Memo-2.2.0.zip) 的 `sd/` 下选择一个固件目录。用 qFlipper 或读卡器将其中的 `apps/Tools/word_memo.fap` 复制到 SD 卡对应目录。**直接下载下表的 Momentum 文件后，需要先改名为 `word_memo.fap`。** 更新前请备份已有文件。

| 设备固件 | API | 直接下载 |
| --- | --- | --- |
| 官方 1.5.1 | 88.2 | [word_memo.fap](https://github.com/NullAura/flipper-word-memo/releases/download/v2.2.0/word_memo.fap) |
| Momentum 012 | 87.1 | [word_memo-mntm-012.fap](https://github.com/NullAura/flipper-word-memo/releases/download/v2.2.0/word_memo-mntm-012.fap) |
| Momentum 009 / 009CN | 79.2 | [word_memo-mntm-009.fap](https://github.com/NullAura/flipper-word-memo/releases/download/v2.2.0/word_memo-mntm-009.fap) |

以上构建均通过对应 SDK 的检查。v2.2 已在 MNTM-009CN 上完成升级、学习进度迁移和重启验证。其他固件请按实际 API 选择，遇到不匹配时可用目标固件的 SDK 重新编译。校验文件见 [SHA256SUMS.txt](https://github.com/NullAura/flipper-word-memo/releases/download/v2.2.0/SHA256SUMS.txt)。

## 内置词库

安装包自带 9 套词库和中文字体。在安装页点「内置 9 套词库」可展开目录。各词库分别记录进度，共计 **40,346 条**，同一单词可能出现在多套词库中。

| 词库 | 词条 | 适合怎样学习 |
| --- | ---: | --- |
| [英语四级](files/dicts/cet4.txt) | 3,849 | 复习 CET-4 词汇 |
| [英语六级](files/dicts/cet6.txt) | 5,407 | 复习 CET-6 词汇，含与四级重合的 3,451 词 |

四、六级使用同一版本的 [ECDICT](https://github.com/skywind3000/ECDICT/tree/39cfb9672c0906b63569e0453c2e6abfb9ab182a)。两个词库按各自的考试标签选词，范围可能与当年考试大纲有所差异。

其他七套包括[考研英语](files/dicts/kaoyan.txt)（5,057）、[雅思英语](files/dicts/ielts.txt)（5,275）、[托福英语](files/dicts/toefl.txt)（6,974）、[GRE](files/dicts/gre.txt)（7,504）、[高考英语](files/dicts/gk.txt)（3,677）、[中考英语](files/dicts/zk.txt)（1,603）和[高频千词](files/dicts/common.txt)（1,000）。高频千词从中考、高考和四级的并集中按 BNC 词频选取。全部七套 ECDICT 词库的中文释义均通过单屏排版检查。详见 [ECDICT 的 MIT 许可](files/ECDICT-LICENSE.txt)。

### 从 v2.0 或 v2.1 升级

重新下载新版 HTML 即可升级。应用保留个人词库与原进度文件。原有四级、考研、雅思等八套词库的路径、内容和顺序与 v2.1 完全一致。

- 首次打开「英语六级」时，应用按单词拼写从旧六级档案继承已会、生词和当前位置。旧版 2,973 个词中有 2,575 个能匹配到新版。未匹配的词不会转移标记。
- 如果当前位置的单词已不在新词库中，就沿着旧词序找下一个能匹配的词。若已到末尾，则停在最后一个匹配词。新版进度单独保存，重开或清空后不会重复导入。四级的学习标记不会改动六级。
- 旧档保留。如需查看旧版中其余 398 个词，可下载[原版六级 TXT](https://raw.githubusercontent.com/NullAura/flipper-word-memo/v2.1.0/files/dicts/cet6.txt)，保留文件内容和换行，改名为 `CET6-v21.txt`，用 qFlipper 或读卡器直接复制到 SD 卡的 `apps_data/word_memo/dicts/`。请勿经过格式转换。首次打开这个个人词库时会从原档恢复全部旧记录，之后单独保存。
- 若提示 `Progress unreadable`，请先备份 SD 卡上的 `apps_data/word_memo/progress/`，检查存储卡和文件后重试。应用会返回词库页，避免覆盖无法读取的进度。

## 导入个人词库

### 使用离线工具

1. 把一个或多个 TXT、CSV、TSV 或 JSON 文件拖入 `Word-Memo.html`，也可点「试用示例」。默认使用 UTF-8，另可选择 GBK / GB18030 或 Big5。
2. 查看词数、合并统计和前五条预览。发现无效词条时，按提示的位置修改源文件，再重新选择。缺字会提示，原文会保留。文件只在本机处理。
3. 输入文件名，例如 `my_words`。退出 Word Memo 和 qFlipper，点 **发送到 Flipper** 并选择设备。同名词典不会被替换。如需中文文件名，请用「保存 TXT」，手动复制到 SD 卡的 **`apps_data/word_memo/dicts/`**。
4. 打开应用，或在词库页长按 OK 刷新。按 **←** 跳到第一份个人词库，再按 **←** 回到英语四级。在第一项按 **↑** 可跳到末尾。

USB 发送支持以字母、数字、下划线或短横线开头的英文文件名，后面还可以有空格和点。中文释义和音标不受文件名限制。设备路径中的 `/ext/` 对应读卡器中的 SD 卡根目录。

Mac 用户也可双击 [导入词典.command](导入词典.command)，使用系统文件选择器批量转换 UTF-8 词表。这个备用入口需要 Python 3.9+，检测到本机 uFBT 和配套 SDK 时可选 USB 发送。

### 直接复制文本

在 UTF-8 文本文件里用竖线或制表符分隔单词和释义，每行一条。保存为 `.txt` 或 `.tsv`，复制到上面的目录。设备直接读取时请省略表头和 CSV 引号。

```text
# 第一周
serendipity|意外发现美好事物的运气；机缘巧合
look up|查阅；抬头看
café|咖啡馆
```

设备识别 UTF-8 BOM、LF、CRLF 及末尾无换行的文件。空行和以 `#` 开头的注释会被忽略。无效编码、空字段、过长的行会被跳过，打开时会提示数量。每个词库最多 16,384 条，超过上限要先拆分。词头最多 95 字节，释义最多 511 字节，文件名含扩展名最多 95 字节。最多识别 32 个个人词库，隐藏文件和子目录会被忽略。

### 命令行转换

转换只用 Python 3.9+ 标准库。在项目根目录运行，Windows 上可用 `py -3` 替换 `python3`。

```sh
python3 tools/import_dict.py words.txt.example --check
python3 tools/import_dict.py words.txt.example -o my_words.txt --strict
python3 tools/import_dict.py class.csv notes.tsv extra.json -o weekly.txt --strict
python3 tools/import_dict.py old.txt --encoding gb18030 --ignore-case -o normalized.txt
```

- CSV、TSV 可用无表头的两列，或用 `word,meaning`、`单词,释义` 等表头从多列中选取。CSV 里含英文逗号或换行的字段要加双引号。
- JSON 支持词义映射、二元数组和对象列表，也识别 Qwerty Learner 的 `name` 和 `trans`。例如 `[{"name":"novel","trans":["小说","新颖的"]}]`。
- 词头按 Unicode NFKC 规范化，释义按 NFC 规范化。换行和多余空白会被整理，重复词条按第一次出现的顺序合并，去重后的多个义项用中文分号连接。默认区分大小写，保留 `US` 和 `us` 的区别。
- 用 `--format txt|csv|tsv|json` 指定格式。`--check` 只预检。`--strict` 遇到坏行时保留已有输出。普通模式报告并跳过坏行。所有模式都禁止把输入文件当成输出文件，缺字只发出警告并保留原文。
- Mac 命令行可运行 `~/.ufbt/toolchain/current/bin/python3 tools/send_dict.py my_words.txt` 发送已生成的文件。如果 USB 连接中断，可能留下隐藏的 `.wm-*.tmp` 文件，应用会忽略它。

## 按键

| 场景 | 按键 | 操作 |
| --- | --- | --- |
| 词库页 | ↑ ↓ / OK | 选择 / 打开，读取时按 Back 取消 |
| 词库页 | ← | 在内置词库和个人词库的首项之间切换（有个人词库时） |
| 词库页 | → / 长按 OK | 查看 SD 路径 / 重新扫描 |
| 单词卡 | OK | 显示释义，长内容按页读完后回到词头 |
| 单词卡 | ← → | 上一词 / 下一词，按住连续切换 |
| 单词卡 | ↑ / ↓ | 标记已会（Known）/ 生词（Again），自动前进 |
| 单词卡 | 长按 OK | 全部单词、复习生词、未学单词、跳转单词或清空进度 |
| 跳转页 | ← → / ↑ ↓ | 逐词 / 大步调整，显示目标词，按 OK 确认 |
| 清空进度 | 长按 OK | 仅清空当前词库的学习位置和标记，Back 取消 |
| 任意页面 | Back / 长按 Back | 返回上一级，词库页退出 / 直接退出 |

每个单词只有一个状态。重复标记不会重复计数，标错后可返回该词改标。复习生词和未学单词时保留普通模式的学习位置。筛选完成后自动回到原位置。

停下操作约 2–3 秒、返回词库或正常退出时，应用会把进度写到 `/ext/apps_data/word_memo/progress/`。每份进度关联词库路径和文件内容。改名或修改内容后会使用新进度，恢复原文件和原路径可以找回旧进度。保存失败时按 OK 重试，按 Back 会放弃未保存的改动。

## 显示与内存

- 字库包含 31,752 个非空字形，汉字用 16 × 16 点阵，拉丁字符和常用音标用 8 × 16 点阵。长释义每页两行，按完整 UTF-8 字符换行。极长的词头也能在单词卡上翻页读全。
- 字库打包在 FAP 资源中，应用只缓存 96 个字形。扩展 B 区及以后的汉字、大多数 emoji 等未收录的字符会显示占位符。详见[字库来源、授权和生成步骤](FONT.md)。
- 每次打开词库时按 2 KiB 分块扫描，每 16 条记录一个位置，索引占用固定 4 KiB。每个词的状态占 2 位。绘图回调只读取已排好的画面，不读 SD 卡。

## 构建与测试

使用适配目标固件的 uFBT SDK。`ufbt` 生成 `dist/word_memo.fap`，`ufbt launch` 构建并推送到连接的设备。仓库保留了 [Momentum 兼容构建脚本](tools/build_momentum_compat.sh)，默认从 `mntm-009` 源码编译。固件 API 不匹配时请切换 SDK 后重新构建。

```sh
ufbt
python3 -m unittest discover -s tests -v
node --test tests/test_dictionary.cjs tests/test_device.cjs
```

主机测试需要 Python 3.9+ 和 C 编译器，在临时目录中校验真实 C 解析、排版、按键和进度逻辑。Web 工具测试使用 Node.js 22，USB 发送测试使用模拟设备。

打包 v2.2.0 时，分别用对应 SDK 生成官方 1.5.1 的 `dist/official/word_memo.fap`、Momentum 012 的 `dist/mntm-012/word_memo.fap` 和 Momentum 009 的 `dist/word_memo.fap`，再运行 `python3 tools/package_release.py`。脚本核对 FAP 元数据和资源，生成 `dist/release/` 下的独立 HTML、ZIP、三个 FAP 和校验文件。浏览器端源码位于 [tools/web](tools/web)，其中的 HTML 是打包模板。

### 重建词库

普通构建直接使用仓库中的 TXT 即可。重建七套 ECDICT 词库时，下载指定版本的 CSV，在仓库根目录运行以下命令。脚本会核对来源文件的 SHA-256、词条数和字形，应用 [释义校对表](tools/ecdict_corrections.json)，再写入目标目录。

```sh
curl -fL -o ecdict.csv https://raw.githubusercontent.com/skywind3000/ECDICT/39cfb9672c0906b63569e0453c2e6abfb9ab182a/ecdict.csv
python3 tools/build_ecdict.py ecdict.csv --output-dir files/dicts
curl -fL -o CET6-v21.txt https://raw.githubusercontent.com/NullAura/flipper-word-memo/v2.1.0/files/dicts/cet6.txt
python3 tools/build_cet6_map.py CET6-v21.txt
```

六级映射文件 `files/cet6.map` 只包含词库校验值、数量和新旧词条序号。修改六级文本后须同时更新映射。

考研和雅思沿用项目基于 [Qwerty Learner](https://github.com/RealKai42/qwerty-learner) 整理的版本。若要自行重做，可运行以下命令。它会读取 `KaoYan_3_T.json` 和 `IELTS_3_T.json` 并写入独立目录。替换原文件会改变进度标识。

```sh
python3 tools/import_exam_dicts.py --source-dir /path/to/public/dicts --output-dir dist/rebuilt
```
