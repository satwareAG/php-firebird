--TEST--
#775: INI defaults on the connect path are read through FB_INI_STR (current value, wire-observable)
--EXTENSIONS--
firebird
--SKIPIF--
<?php include("skipif.inc"); ?>
--INI--
fbird.default_password=masterkey
--FILE--
<?php
require("firebird.inc");

/* The startup (--INI--) password is the shipped default. config.inc (via
 * firebird.inc) and the ini_set() calls below change it at runtime, so the
 * CURRENT and the ORIGINAL value differ. FB_INI_STR must deliver the CURRENT
 * value: a runtime ini_set() has to reach the attach, reading the original
 * (startup) value instead must not. */
ini_set('fbird.default_user', $user);
ini_set('fbird.default_password', 'wrong_password_775');
$bad = @fbird_connect($test_base, '', '');
echo 'wrong runtime password refused: ', var_export($bad === false, true), "\n";

ini_set('fbird.default_password', $password);
$link = fbird_connect($test_base, '', '');
echo 'runtime password attached: ', var_export($link !== false, true), "\n";

// Wire evidence: the server authenticated this attachment as the INI user.
$res = fbird_query($link, 'SELECT TRIM(MON$USER) AS ATT_USER FROM MON$ATTACHMENTS WHERE MON$ATTACHMENT_ID = CURRENT_CONNECTION');
$row = fbird_fetch_assoc($res);
echo 'wire user is INI user: ', var_export($row['ATT_USER'] === $user, true), "\n";
fbird_free_result($res);
fbird_close($link);
?>
--EXPECT--
wrong runtime password refused: true
runtime password attached: true
wire user is INI user: true
--CLEAN--
<?php require_once __DIR__ . '/clean.inc'; ?>
