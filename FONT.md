# Word Memo Bitmap 16

[files/font.bin](files/font.bin) 取自 [GNU Unifont](https://unifoundry.com/unifont/) 18.0.02 标准版的单色点阵，保留原始 8×16 和 16×16 像素。字体子集改名为 Word Memo Bitmap 16，按 [SIL OFL 1.1](files/FONT-LICENSE.txt) 分发。版权信息沿用[同版 BDF](https://ftp.gnu.org/gnu/unifont/unifont-18.0.02/unifont-18.0.02.bdf.gz) 的 COPYRIGHT 字段。发布时请将授权文件与字体一同打包。

## 复现

普通构建和导入新词典都可直接使用仓库中的字体。需要复现时，在仓库根目录运行以下命令，使用 Python 3.9 及以上版本，无需安装第三方库。

```sh
curl -fL -o /tmp/unifont-18.0.02.hex.gz \
  https://unifoundry.com/pub/unifont/unifont-18.0.02/font-builds/unifont-18.0.02.hex.gz
python3 tools/generate_zh_font.py --font /tmp/unifont-18.0.02.hex.gz
```

脚本也接受解压后的 `.hex`。脚本会校验输入，拒绝使用不同版本的字形。

| 文件 | SHA-256 |
| --- | --- |
| 官方 `.hex.gz` | `d3ce17bd594725ae99c2b15b964852d3c697f041c24cb977ea263dbef8363b7c` |
| 解压后的 `.hex` | `4c69f0b8eaa326ff60604a12f41dea810941be7b6458737162df44d8de8d5f1a` |
| 生成的 `font.bin` | `b8bd5a70a83f6b94819948881d7fb29edc5428c7e7d15920476f3da1c477a434` |

## 存储格式

文件共 1,022,472 字节，开头 8 字节是 ASCII 字符串 `WMFONT01`，随后按下列码点区间依次排列。每个区间包含两端，区间之间没有填充。

| 码点 | 主要用途 |
| --- | --- |
| U+0020–U+04FF | ASCII、拉丁字母、国际音标、希腊字母、西里尔字母 |
| U+2000–U+26FF | 标点、数学符号、箭头 |
| U+3000–U+9FFF | 中文标点、假名、汉字扩展 A 区、基本汉字 |
| U+FF00–U+FFEF | 全角和半角字符 |

每个码点占 32 字节，每行 2 字节，共 16 行。行内左侧字节在先，每个字节的最低位对应最左像素。半宽字符的右侧字节为零。有些全角标点也只在左半边有笔画。

共有 31,752 个非空字形。空白、未分配码点和控制符使用全零槽。区间之外的字符没有槽位，包括大多数 emoji 和扩展 B 区及以后的汉字。存储格式逐个码点查字，不包含组合附标的定位或复杂文字塑形数据。
