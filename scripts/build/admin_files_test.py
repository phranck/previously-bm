#!/usr/bin/env python3
"""Tests of admin_files.py: what each file of the interface is served as, how
its bytes are written into the source, and which files are the kit's.

    python3 scripts/build/admin_files_test.py
"""

import unittest

import admin_files
import interface_kit
import kit_faces


class RoutesTest(unittest.TestCase):
    """What a browser asks for, and how long it keeps the answer."""

    def test_route(self):
        """A file's route is its path below the interface's folder."""
        self.assertEqual("/index.html", admin_files.route("previously-admin/web/index.html"))
        self.assertEqual("/parts/dimple.png", admin_files.route("previously-admin/web/parts/dimple.png"))

    def test_content_type(self):
        """A file's type comes from the end of its name, and a name with none
        is read by name; text says its characters are UTF-8."""
        self.assertEqual("text/html; charset=utf-8", admin_files.content_type("previously-admin/web/index.html"))
        self.assertEqual("text/javascript; charset=utf-8", admin_files.content_type("previously-admin/web/previously.js"))
        self.assertEqual("image/png", admin_files.content_type("previously-admin/web/parts/DIMPLE.PNG"))
        self.assertEqual("text/plain; charset=utf-8", admin_files.content_type("previously-admin/web/vendor/LICENSE"))
        self.assertEqual("application/octet-stream", admin_files.content_type("previously-admin/web/vendor/unknown.xyz"))

    def test_cache_control(self):
        """The pictures, faces and the library are kept for a day, the rest is
        asked about."""
        self.assertEqual("public, max-age=86400", admin_files.cache_control("previously-admin/web/parts/dimple.png"))
        self.assertEqual("public, max-age=86400", admin_files.cache_control("previously-admin/web/fonts/OFL.txt"))
        self.assertEqual("public, max-age=86400", admin_files.cache_control("previously-admin/web/vendor/xterm.js"))
        self.assertEqual("no-cache", admin_files.cache_control("previously-admin/web/index.html"))
        self.assertEqual("no-cache", admin_files.cache_control("previously-admin/web/lang/de.json"))


class SourceTest(unittest.TestCase):
    """The source that holds the files."""

    def test_literal(self):
        """A byte is itself where it is printable and not a quote, a backslash
        or a question mark, and a three-digit octal escape otherwise; a line
        holds BYTES_PER_LINE of them."""
        self.assertEqual(['    "ab\\000\\042\\134\\077\\377"'], admin_files.literal(b'ab\x00"\\?\xff'))
        data = bytes([ord("a")] * (admin_files.BYTES_PER_LINE + 1))
        self.assertEqual(['    "%s"' % ("a" * admin_files.BYTES_PER_LINE), '    "a"'], admin_files.literal(data))
        self.assertEqual(['    ""'], admin_files.literal(b""))

    def test_octal_escape_does_not_take_the_next_digit(self):
        """A byte after an escape that is a digit stays a digit: the escape is
        three digits long."""
        self.assertEqual(['    "\\0011"'], admin_files.literal(b"\x011"))

    def test_table(self):
        """Each file is an entry with its route, its type, its tag and how
        long it is kept; the bytes are written once under their index."""
        text = admin_files.source({"previously-admin/web/index.html": (b"<html>", "ab" * 32)}, "a test", {})
        self.assertIn('BuiltFile({.path = "/index.html", .content_type = "text/html; charset=utf-8", .etag = "\\"%s\\"", .cache_control = "no-cache"}, ' % ("ab" * 32), text)
        self.assertIn("constexpr unsigned char kBytes0[] =\n    \"<html>\";", text)
        self.assertIn("std::span<const std::uint8_t>(kBytes0).first(sizeof(kBytes0) - 1)", text)
        self.assertIn("std::span<const BuiltFile> BuiltFiles() { return kBuiltFiles; }", text)

    def test_the_kits_faces(self):
        """A face the kit holds is the kit's array and is not written again."""
        path = next(iter(kit_faces.FACES.values()))
        text = admin_files.source({path: (b"face", "cd" * 32)}, "a test", {admin_files.route(path): "KIT_ARRAY"})
        self.assertIn(', KIT_ARRAY),', text)
        self.assertNotIn("kBytes", text)


class TreeTest(unittest.TestCase):
    """The files of the interface in this tree."""

    def test_every_file_is_in_the_interface(self):
        """The interface's files are all below its folder, and its start page
        is one of them."""
        files = interface_kit.kit_files(admin_files.WEB_FOLDER)
        self.assertIn("previously-admin/web/index.html", files)
        for path in files:
            self.assertTrue(path.startswith(admin_files.WEB_FOLDER), path)

    def test_the_faces_are_the_kits(self):
        """Each face the kit holds is one of the interface's files, so the
        table can point at the kit's arrays."""
        files = {path: (b"", "00" * 32) for path in interface_kit.kit_files(admin_files.WEB_FOLDER)}
        shared = admin_files.shared_faces(files)
        self.assertEqual(len(kit_faces.FACES), len(shared))
        self.assertIn("/fonts/texgyreheros-regular.otf", shared)

    def test_a_face_the_interface_lacks_is_not_shared(self):
        """Only the faces among the files are the kit's."""
        self.assertEqual({}, admin_files.shared_faces({}))


if __name__ == "__main__":
    unittest.main()
