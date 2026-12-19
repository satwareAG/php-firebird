--TEST--
#779: Firebird\DecFloat objects are freed through their own handlers (no misaligned efree)
--EXTENSIONS--
firebird
--SKIPIF--
<?php
if (PHP_OS_FAMILY === 'Windows') die('skip USE_ZEND_ALLOC=0 hands every allocation to the C library, which aborts on an invalid free');
if (!class_exists('Firebird\DecFloat')) die('skip Firebird\DecFloat needs a Firebird 4+ client');
if (!function_exists('proc_open')) die('skip proc_open is not available');
if (!is_readable('/proc/self/maps')) die('skip /proc/self/maps is needed to locate the loaded extension');
--FILE--
<?php
/* zend_objects_store_del() frees object memory at (char *) object - handlers->offset.
 * Every Firebird\* class installs its own handlers in create_object; with the
 * standard handlers (offset 0) the engine frees &intern->std instead of intern.
 * The Zend MM absorbs that misaligned free silently, so the damage only shows as
 * random crashes later. With USE_ZEND_ALLOC=0 every allocation goes to the C
 * library, which aborts on the invalid free (glibc: "free(): invalid pointer"). */

// The child needs the same shared object this process loaded (path differs per lane).
preg_match('~^\S+\s+\S+\s+\S+\s+\S+\s+\S+\s+(\S*/firebird\.so)$~m', file_get_contents('/proc/self/maps'), $m);
$ext = $m[1] ?? '';
$code = '$o = []; for ($i = 0; $i < 2000; $i++) { $o[] = Firebird\DecFloat::fromString("123.456"); }'
      . ' echo "child stringify: ", (string) $o[7], "\n"; unset($o); echo "child ok\n";';
$cmd = escapeshellarg(PHP_BINARY) . ' -n -d extension=' . escapeshellarg($ext) . ' -r ' . escapeshellarg($code) . ' 2>&1';
$proc = proc_open($cmd, [1 => ['pipe', 'w']], $pipes, null, [
    'USE_ZEND_ALLOC=0',
    'PATH=' . (getenv('PATH') ?: '/usr/bin:/bin'),
    'LD_LIBRARY_PATH=' . (getenv('LD_LIBRARY_PATH') ?: ''),
]);
$out = stream_get_contents($pipes[1]);
fclose($pipes[1]);
$exit = proc_close($proc);
echo $out;
echo 'exit=', $exit, "\n";
?>
--EXPECT--
child stringify: 123.456
child ok
exit=0
