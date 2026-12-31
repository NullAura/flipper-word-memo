#!/bin/bash
set -eu
cd "$(dirname "$0")"
sdk="$HOME/.ufbt/toolchain/current/bin/python3"
if [[ ! -x "$sdk" || ! -f "$HOME/.ufbt/current/scripts/flipper/storage.py" || ! -f tools/send_dict.py ]]; then
    sdk=""
fi
exec /usr/bin/osascript - "$PWD/tools/import_dict.py" "$(command -v python3 || echo "$sdk")" "$sdk" "$PWD/tools/send_dict.py" <<'APPLESCRIPT'
on run argv
    if (item 2 of argv) is "" then
        display alert "没有找到 Python 3" message "请使用安装了 Python 3.9 或更高版本的 Mac。"
        return
    end if
    try
        set sources to choose file with prompt "选择 UTF-8 的 TXT、CSV、TSV 或 JSON 词表，可多选合并" with multiple selections allowed
        set destination to choose file name with prompt "选择词典保存位置，保留 .txt 后缀" default name "my_words.txt"
    on error number -128
        return
    end try

    set cmd to quoted form of (item 2 of argv) & " -X utf8 " & quoted form of (item 1 of argv) & " --strict"
    repeat with sourceFile in sources
        set cmd to cmd & " " & quoted form of (POSIX path of sourceFile)
    end repeat
    set outputPath to quoted form of (POSIX path of destination)
    try
        set reportText to do shell script cmd & " -o " & outputPath & " 2>&1"
    on error reason
        if (length of reason) > 650 then set reason to (text 1 thru 650 of reason) & "…（仅显示开头）"
        display alert "导入失败，未写入词典" message reason as warning
        return
    end try
    set choices to {"在 Finder 中显示"}
    if (item 3 of argv) is not "" then
        set end of choices to "发送到 Flipper"
        set reportText to reportText & return & return & "USB 发送前，请退出 Word Memo 和 qFlipper 等工具，只连接一台 Flipper。"
    end if
    set choice to button returned of (display dialog reportText with title "词典已生成" buttons choices default button 1)
    if choice is "发送到 Flipper" then
        try
            set resultText to do shell script quoted form of (item 3 of argv) & " -X utf8 " & quoted form of (item 4 of argv) & " " & outputPath & " 2>&1"
            display alert "词典已发送" message resultText
            return
        on error reason
            display alert "未确认发送成功，已保留本地词典" message reason as warning
        end try
    end if
    do shell script "/usr/bin/open -R " & outputPath
end run
APPLESCRIPT
