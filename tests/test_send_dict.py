"""USB workflow tests. The uFBT SDK and hardware are never opened."""

import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import MagicMock, Mock, call

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import send_dict


ABSENT = b"Storage error: file/dir not exist\r\n"
EXISTS = b"File, size: 123b\r\n"


class SendTest(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.local = Path(folder.name) / "my list.txt"
        self.local.write_bytes("word|单词\n".encode())
        self.target = f"{send_dict.DICT_DIR}/{self.local.name}"
        self.port = Mock(return_value="mock-usb")
        self.factory = MagicMock()
        self.storage = self.factory.return_value.__enter__.return_value
        self.storage.has_error.side_effect = lambda data: data.startswith(b"Storage error:")
        self.storage.get_error.return_value.name = "NOT_EXIST"
        self.storage.hash_local.return_value = "digest"
        self.storage.hash_flipper.return_value = "digest"

    def send(self, *responses):
        self.storage.read.until.side_effect = responses
        return send_dict.send(self.local, self.port, self.factory)

    def test_validates_both_hashes_and_only_uploads_to_temporary_path(self):
        self.assertEqual(self.send(ABSENT, ABSENT, ABSENT, b"\r\n"), self.target)
        self.assertTrue(self.factory.return_value.port.exclusive)
        self.storage.exist_dir.assert_called_once_with(send_dict.DICT_DIR)
        temp = self.storage.send_file.call_args.args[1]
        self.assertTrue(temp.startswith(send_dict.DICT_DIR + "/.wm-"))
        self.assertTrue(temp.endswith(".tmp"))
        self.storage.send_file.assert_called_once_with(str(self.local), temp)
        self.assertEqual(self.storage.send_and_wait_eol.call_args_list, [
            call(f'storage stat "{self.target}"\r'),
            call(f'storage stat "{temp}"\r'),
            call(f'storage stat "{self.target}"\r'),
            call(f'storage rename "{temp}" "{self.target}"\r'),
        ])
        self.assertEqual(self.storage.hash_flipper.call_args_list, [call(temp), call(self.target)])
        self.storage.remove.assert_not_called()

    def test_non_ascii_and_command_characters_rejected_before_connection(self):
        for name in ("词典.txt", "my\nname.txt", 'test".txt', "test.csv"):
            with self.assertRaisesRegex(ValueError, "ASCII"):
                send_dict.send(self.local.with_name(name), self.port, self.factory)
        self.port.assert_not_called()

    def test_no_unique_device_or_no_directory(self):
        self.port.return_value = None
        with self.assertRaisesRegex(ValueError, "一台"):
            self.send()
        self.factory.assert_not_called()
        self.port.return_value = "mock-usb"
        self.storage.exist_dir.return_value = False
        with self.assertRaisesRegex(ValueError, "词库目录"):
            self.send()
        self.storage.send_file.assert_not_called()

    def test_refuses_existing_target_or_temp_and_stat_failures(self):
        for responses in ([EXISTS], [ABSENT, EXISTS], [b"Directory"], [b"unknown"]):
            with self.assertRaises(ValueError):
                self.send(*responses)
        self.storage.get_error.return_value.name = "DENIED"
        with self.assertRaisesRegex(ValueError, "无法确认"):
            self.send(b"Storage error: access denied")
        self.storage.send_file.assert_not_called()
        self.storage.remove.assert_not_called()

    def test_late_conflict_or_bad_hash_removes_only_temp(self):
        for digest in ("digest", "mismatch"):
            self.storage.hash_flipper.return_value = digest
            with self.assertRaises(ValueError):
                self.send(ABSENT, ABSENT, EXISTS)
            temp = self.storage.send_file.call_args.args[1]
            self.storage.remove.assert_called_with(temp)
        for args in self.storage.send_and_wait_eol.call_args_list:
            self.assertNotIn("rename", args.args[0])

    def test_rename_failure_or_final_hash_failure_never_reports_success(self):
        with self.assertRaisesRegex(ValueError, "重命名"):
            self.send(ABSENT, ABSENT, ABSENT, b"Storage error: file/dir already exist")
        self.storage.hash_flipper.side_effect = ["digest", "bad"]
        with self.assertRaisesRegex(ValueError, "最终文件"):
            self.send(ABSENT, ABSENT, ABSENT, b"")
        self.assertNotIn(call(self.target), self.storage.remove.call_args_list)

    def test_timeout_stops_without_further_device_commands(self):
        self.storage.send_file.side_effect = send_dict.timeout
        with self.assertRaisesRegex(RuntimeError, "超时"):
            self.send(ABSENT, ABSENT)
        self.storage.hash_flipper.assert_not_called()
        self.storage.remove.assert_not_called()
        self.factory.return_value.__exit__.assert_called_once()


if __name__ == "__main__":
    unittest.main()
