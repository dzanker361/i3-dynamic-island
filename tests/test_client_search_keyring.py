"""Client search (laptop variant): the Drive key is remembered for the session."""
import importlib.util, os, subprocess, sys, tempfile, unittest
from pathlib import Path

SCRIPT = Path(__file__).resolve().parents[1] / "island-client-search.py"
spec = importlib.util.spec_from_file_location("client_search_i3", SCRIPT)
cs = importlib.util.module_from_spec(spec)
spec.loader.exec_module(cs)
try:
    import cryptography  # noqa: F401
    HAVE_CRYPTO = True
except ImportError:
    HAVE_CRYPTO = False


def keyring_works():
    salt = os.urandom(16)
    ok = cs.keyring_store(salt, b"k" * 32)
    cs.keyring_forget(salt)
    return ok


@unittest.skipUnless(HAVE_CRYPTO, "python-cryptography chybí")
class LaptopKeyCache(unittest.TestCase):
    def setUp(self):
        if not keyring_works():
            self.skipTest("kernel keyring není dostupný")
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        saved = (cs.DATA_DIR, cs.DATA_FILE)
        cs.DATA_DIR = Path(self.tmp.name)
        cs.DATA_FILE = cs.DATA_DIR / "drive.enc"
        self.addCleanup(lambda: (setattr(cs, "DATA_DIR", saved[0]), setattr(cs, "DATA_FILE", saved[1])))
        self.salt = os.urandom(16)
        self.key = cs.derive_key("tajne-heslo", self.salt, 10)   # fast scrypt for the test
        self.data = {"schema": 3, "root": cs.DRIVE_ROOT, "exclude": cs.EXCLUDE, "updated": 1.0,
                     "full_stamp": 1.0, "root_id": None,
                     "items": [{"Path": "Novák Jan", "ID": "abc_1", "IsDir": True}]}
        cs.DATA_FILE.write_bytes(cs.encrypt_blob(self.data, self.key, self.salt, 10))
        self.addCleanup(cs.keyring_forget, self.salt)

    def test_no_key_means_password_dialog(self):
        self.assertIsNone(cs.unlock_from_keyring())

    def test_remembered_key_unlocks_without_password(self):
        self.assertEqual(cs.file_salt(), self.salt)
        cs.keyring_store(self.salt, self.key)
        key, salt, data = cs.unlock_from_keyring()
        self.assertEqual((key, salt), (self.key, self.salt))
        self.assertEqual(data["items"][0]["Path"], "Novák Jan")
        # the real password still decrypts the same file
        self.assertEqual(cs.decrypt_blob(cs.DATA_FILE.read_bytes(), "tajne-heslo")[2], data)

    def test_stale_key_dropped(self):
        cs.keyring_store(self.salt, b"x" * 32)
        self.assertIsNone(cs.unlock_from_keyring())
        self.assertIsNone(cs.keyring_load(self.salt))

    def test_new_list_new_salt_ignores_old_key(self):
        cs.keyring_store(self.salt, self.key)
        other = os.urandom(16)
        cs.DATA_FILE.write_bytes(cs.encrypt_blob(self.data, cs.derive_key("jine-heslo", other, 10), other, 10))
        self.assertIsNone(cs.unlock_from_keyring())

    def test_key_shared_between_processes(self):
        code = ("import importlib.util,sys;s=importlib.util.spec_from_file_location('c',sys.argv[1]);"
                "c=importlib.util.module_from_spec(s);s.loader.exec_module(c);salt=bytes.fromhex(sys.argv[3]);"
                "print(c.keyring_store(salt,b'K'*32) if sys.argv[2]=='store' else c.keyring_load(salt)==b'K'*32)")
        salt = os.urandom(16).hex()
        self.addCleanup(cs.keyring_forget, bytes.fromhex(salt))
        run = lambda a: subprocess.run([sys.executable, "-I", "-c", code, str(SCRIPT), a, salt],
                                       capture_output=True, text=True, timeout=20).stdout.strip()
        self.assertEqual(run("store"), "True")
        self.assertEqual(run("load"), "True")


class Wiring(unittest.TestCase):
    def test_ui_uses_keyring(self):
        src = SCRIPT.read_text()
        self.assertIn("remembered = unlock_from_keyring()", src)
        self.assertIn("keyring_store(crypto['salt'], crypto['key'])", src)
        self.assertNotIn("keyring_store(password", src)
        self.assertIn("widget.bind('<Control-l>', lock_drive)", src)
        self.assertIn("def i3_ranger_workspace", src)   # notebook (i3) variant is kept


if __name__ == "__main__":
    unittest.main()
