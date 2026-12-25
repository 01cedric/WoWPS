import importlib.util
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location("pkg_validation", ROOT / "tools/ps4/validate_pkg.py")
validation = importlib.util.module_from_spec(spec)
spec.loader.exec_module(validation)


class PackageValidationTest(unittest.TestCase):
    def test_ok_checks(self):
        self.assertTrue(validation.validation_passed("[OK] Hash\n description\n[OK] Signature\n", 0))

    def test_false_success_refused(self):
        for output in ("", "No usable version of libssl was found\n",
                       "[ERROR] Hash invalid\n", "[OK] Hash\n[WARN] NoKey\n",
                       "[OK] Hash\n[ERROR] Signature invalid\n", "[FAIL] unknown outcome\n",
                       "[OK] Hash\n  [ERROR] Signature invalid\n", "[OK] Hash\nError: incomplete\n"):
            with self.subTest(output=output):
                self.assertFalse(validation.validation_passed(output, 0))
        self.assertFalse(validation.validation_passed("[OK] Hash\n", 1))

    def test_production_package_uses_strict_guard(self):
        script = (ROOT / "tools/ps4/package.sh").read_text()
        self.assertIn('python3 "$REPO_DIR/tools/ps4/validate_pkg.py" "$TOOLS/PkgTool.Core"', script)


if __name__ == "__main__":
    unittest.main()
