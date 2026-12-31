#!/usr/bin/env python3
"""Install a new Word Memo .txt via the macOS uFBT SDK."""

import argparse
import io
import logging
import re
import secrets
import signal
import sys
from contextlib import redirect_stdout
from pathlib import Path


DICT_DIR = "/ext/apps_data/word_memo/dicts"


def command(storage, line):
    storage.send_and_wait_eol(line + "\r")
    return storage.read.until(storage.CLI_PROMPT).strip()


def require_absent(storage, path):
    # FlipperStorage.exist() also returns False for denied access and I/O errors.
    response = command(storage, f'storage stat "{path}"').split(b"\r\n", 1)[0]
    if storage.has_error(response):
        if storage.get_error(response).name == "NOT_EXIST":
            return
    elif response.startswith((b"File, size:", b"Directory")):
        raise ValueError(f"设备上已有 {path}，请改用新的文件名。")
    raise ValueError(f"无法确认 {path} 是否存在，请检查 SD 卡。")


def upload(storage, source):
    if not storage.exist_dir(DICT_DIR):
        raise ValueError("设备缺少词库目录，请先运行一次新版 Word Memo 再退出。")
    target = f"{DICT_DIR}/{source.name}"
    temp = f"{DICT_DIR}/.wm-{secrets.token_hex(8)}.tmp"
    require_absent(storage, target)
    require_absent(storage, temp)
    expected = storage.hash_local(str(source))
    # SDK send_file removes an existing destination. Never pass a real deck name.
    with redirect_stdout(io.StringIO()):
        storage.send_file(str(source), temp)
    try:
        if storage.hash_flipper(temp) != expected:
            raise ValueError("传输校验失败，请检查 USB 连接。")
        require_absent(storage, target)
        if command(storage, f'storage rename "{temp}" "{target}"'):
            raise ValueError("设备未能重命名临时文件，请检查文件名和固件支持。")
    except ValueError:
        storage.remove(temp)
        raise
    if storage.hash_flipper(target) != expected:
        raise ValueError(f"无法确认最终文件完整，请检查 {target}。")
    return target


def send(source, resolve_port, storage_class):
    if len(source.name) > 95 or not re.fullmatch(
        r"[a-z0-9_-][a-z0-9_ .-]*\.txt", source.name, re.ASCII | re.IGNORECASE
    ):
        raise ValueError(
            "USB 发送仅支持 ASCII 文件名，请使用英文字母、数字、空格、点、下划线或短横线，"
            "例如 my_words.txt。中文文件名请通过 Finder 手动复制。"
        )
    if not source.is_file() or not source.stat().st_size:
        raise ValueError("请选择已生成的非空 .txt 词典。")
    port = resolve_port(logging.getLogger("WordMemo"))
    if not port:
        raise ValueError("请用 USB 仅连接一台 Flipper，并退出 qFlipper 等串口工具。")
    device = storage_class(port)
    device.port.exclusive = True
    with device as storage:
        return upload(storage, source)


def timeout(signum, frame):
    raise RuntimeError("USB 发送超时，请关闭 qFlipper 等串口工具，检查连接和 SD 卡。")


def main():
    parser = argparse.ArgumentParser(description="发送新词典到唯一的 USB Flipper，发送前请关闭 qFlipper")
    parser.add_argument("source", type=Path, help="已生成的 .txt 词典")
    source = parser.parse_args().source
    sys.path.insert(0, str(Path.home() / ".ufbt/current/scripts"))
    try:
        from flipper.storage import FlipperStorage
        from flipper.utils.cdc import resolve_port
    except ImportError:
        parser.exit(1, "需要本机 uFBT SDK 及其配套 Python。也可通过 Finder 手动复制。\n")

    # SDK BufferedRead.until waits indefinitely if the CLI stops answering.
    signal.signal(signal.SIGALRM, timeout)
    try:
        signal.alarm(30 + source.stat().st_size // 32768)
        target = send(source, resolve_port, FlipperStorage)
    except Exception as error:
        parser.exit(1, f"发送失败，{error}\n")
    finally:
        signal.alarm(0)
    print(f"已校验 {target}，请重新打开 Word Memo。")


if __name__ == "__main__":
    main()
