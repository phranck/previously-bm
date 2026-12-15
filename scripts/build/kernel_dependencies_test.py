#!/usr/bin/env python3
"""Exercise the real kernel makefile in an isolated source and output tree.

    python3 scripts/build/kernel_dependencies_test.py

Requires the pinned Arm toolchain and built Pi 4 libraries (make pi4).
The fixture owns every source, generated header, object and dependency file
it changes. It never touches production source timestamps or build outputs.
"""

import difflib
import hashlib
import json
import os
import re
import shutil
from pathlib import Path
import subprocess
import tempfile
import unittest

import make_environment

ROOT = Path(__file__).resolve().parents[2]
# Fixture makes own their parallel jobs, without the parent make's job server.
MAKE_ENV = make_environment.without_parent_make()
# Previous's host module, which says where Previous finds config.h and what
# goes before each of its files.
HOST_MODULE = ROOT / 'emulator/previous/host/module.mk'
# One of its settings that Previous's build reads, name and value.
HOST_SETTING = re.compile(r'^(PRVSLY_PREVIOUS_(?:INCLUDE|PREFIX)) := (\S+)$', re.M)
# SLiRP's ntp.c in Previous's export, which the fixture's own patch changes.
NTP_SOURCE = 'third_party/previous/src/slirp/ntp.c'
# The fixture's patch of ntp.c, so the tests of a patched object do not depend
# on which patches patches/previous/ holds.
NTP_PATCH = 'fixtures/ntp_probe.diff'
# The line the fixture's patch puts before the first line of ntp.c.
NTP_PROBE_LINE = '/* previously-deps fixture */\n'
# How far back the fixture's own files are moved between two builds: two
# seconds, more than the whole second GNU make 3.81 compares times in.
EARLIER_NS = 2_000_000_000
# The file the kernel's makefile writes the test setting into, for the
# fixture's board (PRVSLY_TEST_API in scripts/build/kernel.mk).
TEST_API_STAMP = 'build/pi4/prvsly_test_api.h'


def previous_host_variables():
    """make's command-line settings of PRVSLY_PREVIOUS_INCLUDE and
    PRVSLY_PREVIOUS_PREFIX, read from Previous's host module. The fixture's
    tree links its folders, and the find in scripts/build/modules.mk does not
    follow a link, so no module.mk of the fixture's is read."""
    return ['%s=%s' % setting for setting in HOST_SETTING.findall(HOST_MODULE.read_text())]


class KernelDependenciesTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.stdlib = ROOT / 'build/pi4/circle-stdlib'
        if not (cls.stdlib / '.built').exists():
            raise unittest.SkipTest('build Pi 4 libraries with make pi4 first')
        cls.compiler_bin = make_environment.toolchain_bin(ROOT)

    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory(prefix='previously-deps-')
        self.addCleanup(self.temporary.cleanup)
        self.folder = Path(self.temporary.name)
        for name in ['scripts', 'third_party', 'emulator', 'admin', 'boards', 'patches']:
            (self.folder / name).symlink_to(ROOT / name, target_is_directory=True)
        self.fixtures = self.folder / 'fixtures'
        self.fixtures.mkdir()
        self.write('value.h', '#define VALUE 7\n')
        self.write('generated.hpp', '#define GENERATED 5\n')
        self.write('probe.cpp', '#include "value.h"\n#include "generated.hpp"\n'
                               'int probe() { return VALUE + GENERATED; }\n')
        self.write('cprobe.c', '#include "value.h"\nint probe_c(void) { return VALUE; }\n')
        self.write('aprobe.S', '#include "value.h"\n.text\n.global probe_asm\n'
                              'probe_asm:\n mov w0, #VALUE\n ret\n')
        self.log = self.folder / 'compiler.jsonl'
        for name, compiler in [('c', 'gcc'), ('cpp', 'g++')]:
            executable = str(Path(self.compiler_bin) / ('aarch64-none-elf-' + compiler))
            wrapper = self.folder / ('compiler-' + name)
            wrapper.write_text(
                '#!/usr/bin/env python3\nimport json, os, sys\n'
                'with open(' + repr(str(self.log)) + ', "a") as log:\n'
                '    log.write(json.dumps(sys.argv[1:]) + "\\n")\n'
                'os.execv(' + repr(executable) + ', [' + repr(executable) + '] + sys.argv[1:])\n')
            wrapper.chmod(0o755)
        self.objects = ['build/pi4/obj/fixtures/' + name + '.o'
                        for name in ['probe', 'cprobe', 'aprobe']]
        self.command = [
            'make', '-s', '-j3', '-f', str(ROOT / 'scripts/build/kernel.mk'),
            'BOARD=pi4', 'STDLIB=' + str(self.stdlib), 'OBJS=' + ' '.join(self.objects),
            'BUILT_MODULES=fixture', 'PRVSLY_KIT_HEADERS=fixtures/generated.hpp',
            'PRVSLY_VERSION=fixture', 'PRVSLY_COMMIT=fixture', 'PRVSLY_CCACHE=',
            'CC=' + str(self.folder / 'compiler-c'),
            'CPP=' + str(self.folder / 'compiler-cpp'),
            'AS=' + str(self.folder / 'compiler-c')]
        self.environment = dict(MAKE_ENV, PATH=self.compiler_bin + ':' + os.environ['PATH'])

    def write(self, name, content):
        """Writes the fixture NAME, newer than every output a build made."""
        path = self.fixtures / name
        if list((self.folder / 'build').rglob('*.o')):
            self.earlier()
        path.write_text(content)
        return path

    def ntp_patch(self):
        """Writes NTP_PATCH, which puts NTP_PROBE_LINE before the first line
        of the export's ntp.c, and returns make's setting that applies it as
        the only patch of Previous."""
        original = (ROOT / NTP_SOURCE).read_text().splitlines(keepends=True)
        self.write(Path(NTP_PATCH).name, ''.join(difflib.unified_diff(
            original, [NTP_PROBE_LINE] + original, 'a/src/slirp/ntp.c', 'b/src/slirp/ntp.c')))
        return 'PREVIOUS_PATCHES=' + NTP_PATCH

    def earlier(self):
        """Moves the times of the fixture's own inputs and outputs back by
        EARLIER_NS, keeping their order. GNU make 3.81 compares whole
        seconds, so what the next build writes is then newer than all of
        them without waiting for the wall clock."""
        for subtree in [self.fixtures, self.folder / 'build']:
            for owned in subtree.rglob('*'):
                if owned.is_file() and not owned.is_symlink():
                    stamp = owned.stat()
                    os.utime(owned, ns=(stamp.st_atime_ns, stamp.st_mtime_ns - EARLIER_NS))

    def build(self, *options, succeeds=True):
        self.log.write_text('')
        result = subprocess.run(self.command + list(options) + self.objects,
                                cwd=self.folder, env=self.environment, text=True, capture_output=True)
        if succeeds:
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        else:
            self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
        calls = [json.loads(line) for line in self.log.read_text().splitlines()]
        return [call for call in calls if '-c' in call], [call for call in calls if '-M' in call]

    def test_compilation_keeps_dependencies_without_a_second_pass(self):
        compiles, scans = self.build()
        self.assertEqual(len(compiles), 3)
        self.assertEqual(scans, [], 'dependency generation must be part of compilation')
        self.assertTrue(all((self.folder / obj.replace('.o', '.d')).exists() for obj in self.objects))
        self.assertEqual(self.build(), ([], []), 'an unchanged build does no compilation')

    def test_header_changes_and_deleted_dependency_files_rebuild(self):
        self.build()
        self.write('value.h', '#define VALUE 8\n')
        compiles, scans = self.build()
        self.assertEqual(len(compiles), 3)
        self.assertEqual(scans, [])
        dependency = self.folder / self.objects[0].replace('.o', '.d')
        dependency.unlink()
        compiles, scans = self.build()
        self.assertEqual(len(compiles), 1)
        self.assertEqual(scans, [])
        self.assertTrue(dependency.exists())

    def test_moved_header_and_generated_header_rebuild(self):
        self.build()
        (self.fixtures / 'value.h').rename(self.fixtures / 'renamed.h')
        for name in ['probe.cpp', 'cprobe.c', 'aprobe.S']:
            path = self.fixtures / name
            self.write(name, path.read_text().replace('value.h', 'renamed.h'))
        compiles, scans = self.build()
        self.assertEqual(len(compiles), 3)
        self.assertEqual(scans, [])
        self.write('generated.hpp', '#define GENERATED 9\n')
        compiles, scans = self.build()
        self.assertEqual(len(compiles), 1)
        self.assertEqual(scans, [])

    def test_system_header_dependencies_are_retained(self):
        vendor = self.fixtures / 'vendor'
        vendor.mkdir()
        (vendor / 'vendor.hpp').write_text('#define VENDOR 3\n')
        self.write('probe.cpp', '#include <vendor.hpp>\nint probe() { return VENDOR; }\n')
        self.command.append('EXTRAINCLUDE=-isystem ' + str(vendor))
        self.build()
        dependency = self.folder / self.objects[0].replace('.o', '.d')
        self.assertIn('vendor.hpp', dependency.read_text())

    def test_dry_run_does_not_compile_or_rewrite_dependencies(self):
        self.build()
        before = {p: p.stat().st_mtime_ns for p in (self.folder / 'build').rglob('*.d')}
        compiles, scans = self.build('-n', '-W', 'fixtures/probe.cpp')
        self.assertEqual(compiles, [])
        self.assertEqual(scans, [], 'make -n must not run dependency generation')
        self.assertEqual(before, {p: p.stat().st_mtime_ns for p in before})

    def test_cache_reuse_and_generated_header_invalidation(self):
        cache = os.environ.get('PRVSLY_TEST_CCACHE') or shutil.which('ccache')
        if not cache:
            self.skipTest('ccache is optional; set PRVSLY_TEST_CCACHE to test it')
        config = self.folder / 'ccache.conf'
        config.write_text('')
        self.environment = {key: value for key, value in self.environment.items()
                            if not key.startswith('CCACHE_')}
        self.environment.update(CCACHE_DIR=str(self.folder / 'cache'),
                                CCACHE_CONFIGPATH=str(config))
        compiler = str(Path(self.compiler_bin) / 'aarch64-none-elf-')
        self.command += ['PRVSLY_CCACHE=' + cache, 'CC=' + compiler + 'gcc',
                         'CPP=' + compiler + 'g++', 'AS=' + compiler + 'gcc']

        def stats():
            output = subprocess.check_output([cache, '--print-stats'],
                                             env=self.environment, text=True)
            return dict(line.split() for line in output.splitlines())

        def hashes():
            return [hashlib.sha256((self.folder / obj).read_bytes()).hexdigest()
                    for obj in self.objects]

        self.build()
        original = hashes()
        cold = stats()
        for obj in self.objects:
            (self.folder / obj).unlink()
        self.build()
        warm = stats()
        self.assertEqual(hashes(), original)
        self.assertGreater(int(warm['direct_cache_hit']) + int(warm['preprocessed_cache_hit']),
                           int(cold['direct_cache_hit']) + int(cold['preprocessed_cache_hit']))
        self.write('generated.hpp', '#define GENERATED 42\n')
        self.build()
        changed = hashes()
        self.assertNotEqual(changed[0], original[0])
        self.assertEqual(changed[1:], original[1:])
        self.assertGreater(int(stats()['cache_miss']), int(warm['cache_miss']))

    def test_boot_fixture_pin_cannot_leak_into_the_next_build(self):
        pin = 'ab' * 32
        option = 'PRVSLY_BOOT_PIN=' + pin
        stamp = self.folder / 'build/pi4/prvsly_boot_fixture.h'
        self.write('probe.cpp', '#include "prvsly_boot_fixture.h"\n'
                                '#ifndef PRVSLY_BOOT_PIN\n#define PRVSLY_BOOT_PIN "ordinary"\n#endif\n'
                                'const char *probe() { return PRVSLY_BOOT_PIN; }\n')
        obj = self.folder / self.objects[0]
        self.build('PRVSLY_TEST_API=0', option, succeeds=False)
        self.build('PRVSLY_TEST_API=1', 'PRVSLY_BOOT_PIN=invalid', succeeds=False)
        self.environment['PRVSLY_BOOT_PIN'] = pin
        self.build('PRVSLY_TEST_API=1', succeeds=False)
        del self.environment['PRVSLY_BOOT_PIN']
        self.assertFalse(stamp.exists())
        for ordinary in ('1', '0'):
            self.build('PRVSLY_TEST_API=1', option)
            self.assertIn(pin.encode(), obj.read_bytes())
            self.build('-n', 'PRVSLY_TEST_API=0')
            self.assertIn(pin, stamp.read_text())
            self.earlier()
            self.build('PRVSLY_TEST_API=' + ordinary)
            self.assertNotIn(pin.encode(), obj.read_bytes())
            self.assertIn(b'ordinary', obj.read_bytes())
            self.assertFalse(stamp.read_text().strip())
            self.earlier()

    def test_previous_flags_follow_test_api(self):
        self.build()
        flags = self.folder / 'build/pi4/previous_flags'
        release = flags.read_text()
        self.assertIn('-DPRVSLY_TEST_API=0', release)
        self.build('PRVSLY_TEST_API=1')
        test = flags.read_text()
        self.assertIn('-DPRVSLY_TEST_API=1', test)
        self.assertNotEqual(test, release, 'the test setting must rebuild Previous objects')

    def test_a_make_that_only_asks_leaves_the_test_setting(self):
        """make -n and make -q of a release, as release_inputs.py and tidy.sh
        run them, leave the test build's setting as the last build wrote it,
        and only a build writes the release's (#822)."""
        stamp = self.folder / TEST_API_STAMP
        self.build('PRVSLY_TEST_API=1')
        test = stamp.read_text()
        for options in (['-n'], ['-q'], ['--no-print-directory', '-p', '-q']):
            subprocess.run(self.command + options + ['PRVSLY_TEST_API=0'] + self.objects,
                           cwd=self.folder, env=self.environment, capture_output=True, check=False)
            self.assertEqual(stamp.read_text(), test, options)
        self.build('PRVSLY_TEST_API=0')
        self.assertNotEqual(stamp.read_text(), test)


    def test_previous_objects_follow_the_headers_they_include(self):
        """A plain object of Previous and a patched one, SLiRP's cksum.c and
        ntp.c with the fixture's patch, are built again when a header they
        include changes, and only then. The header is a fixture put before
        each of Previous's files, as the board's prefix is."""
        self.write('previous_probe.h', '#define PREVIOUS_PROBE 1\n')
        options = ['PREVIOUS_BOARD_PREFIX=-include boards/raspberry-pi/posix/posix.h -include fixtures/previous_probe.h']
        options += previous_host_variables() + [self.ntp_patch()]
        self.objects = ['build/pi4/previous/slirp/cksum.o', 'build/pi4/previous/slirp/ntp.o']
        compiles, scans = self.build(*options)
        self.assertEqual(len(compiles), 2)
        self.assertEqual(scans, [], 'dependency generation must be part of compilation')
        for obj in self.objects:
            dependency = (self.folder / obj.replace('.o', '.d')).read_text()
            self.assertIn('fixtures/previous_probe.h', dependency)
            self.assertIn('emulator/previous/host/prefix.h', dependency)
        self.assertEqual(self.build(*options), ([], []), 'an unchanged build does no compilation')
        self.write('previous_probe.h', '#define PREVIOUS_PROBE 2\n')
        compiles, scans = self.build(*options)
        self.assertEqual(sorted(call[call.index('-o') + 1] for call in compiles), sorted(self.objects))
        self.assertEqual(scans, [])


    def test_a_patch_taken_away_builds_its_object_from_the_export(self):
        """ntp.o, built from the patched copy, names the copy's ntp.c in its
        dependency file. Once the fixture's patch of ntp.c is taken away the
        copy holds no ntp.c, and the next build compiles ntp.c from the
        export rather than keeping the object or stopping on the file that
        is gone. That build applies patches/previous/, none of which changes
        ntp.c."""
        options = previous_host_variables()
        self.objects = ['build/pi4/previous/slirp/ntp.o']
        compiles, _ = self.build(self.ntp_patch(), *options)
        self.assertEqual([call[-1] for call in compiles], ['build/pi4/previous-patched/src/slirp/ntp.c'])
        self.assertIn('previous-patched/src/slirp/ntp.c', (self.folder / 'build/pi4/previous/slirp/ntp.d').read_text())
        self.earlier()
        compiles, _ = self.build(*options)
        self.assertEqual([call[-1] for call in compiles], [NTP_SOURCE])


    def test_a_copy_made_again_does_not_stop_the_build(self):
        """While the patched copy is made again, the copy's ntp.c that
        ntp.o's dependency file names is gone for a moment. A parallel build
        that asks for it then waits for the copy rather than stopping on a
        file it has no rule for."""
        options = previous_host_variables() + [self.ntp_patch()]
        self.objects = ['build/pi4/previous/slirp/ntp.o']
        self.build(*options)
        shutil.rmtree(self.folder / 'build/pi4/previous-patched')
        compiles, _ = self.build(*options)
        self.assertEqual([call[-1] for call in compiles], ['build/pi4/previous-patched/src/slirp/ntp.c'])

    def test_disabled_dependency_checking_still_compiles(self):
        compiles, scans = self.build('CHECK_DEPS=0')
        self.assertEqual(len(compiles), 3)
        self.assertEqual(scans, [])
        self.assertFalse(list((self.folder / 'build').rglob('*.d')))


if __name__ == '__main__':
    unittest.main()
