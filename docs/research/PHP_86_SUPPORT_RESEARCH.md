# PHP 8.6 support research

Researched 2026-12-19 on the `fix/775-php86-compat` branch (extension 13.4.1,
`main` @ 44125ea plus the #775/#779 fixes). Purpose: know every PHP 8.6 change
that touches this extension, and establish which PHP version is the lowest one
still supported.

Sources, all fetched on 2026-12-19: php-src `PHP-8.6` branch (head de61cbaf):
`UPGRADING`, `UPGRADING.INTERNALS`, `ext/pdo/php_pdo_driver.h`,
`main/php_streams.h`, `Zend/zend_API.h`, `Zend/zend_object_handlers.h`,
`Zend/zend_string.h`, `Zend/zend_modules.h` (8.5 files via the `PHP-8.5`
branch for diffs); php.net `supported-versions.php`, the release JSON API and
the 2026 news archive; Docker Hub tag API and docker-library docs;
formulae.brew.sh; windows.php.net download page; downloads.php.net SDK index;
GitHub run logs of this repository; headers inside the local lane containers.

Every "our code" statement below was checked with `git grep` against the
tracked C/C++ sources, tests and stubs, or by building and running the suite
on the PHP 8.6 lane. Items not verified are marked.

## 1. Release and support facts

| Branch | GA | Active support until | Security fixes until | Latest release | `ZEND_MODULE_API_NO` | Official Windows toolset |
|---|---|---|---|---|---|---|
| 8.2 | 2022-12-08 | 2024-12-31 | **2026-12-31** | 8.2.37 (2026-12-17) | 20220829 | vs16 |
| 8.3 | 2023-11-23 | 2025-12-31 | 2027-12-31 | 8.3.38 (2026-12-17) | 20230831 | vs16 |
| 8.4 | 2024-11-21 | 2026-12-31 | 2028-12-31 | 8.4.29 (2026-12-17) | 20240924 | vs17 |
| 8.5 | 2025-11-20 | 2027-12-31 | 2029-12-31 | 8.5.14 (2026-12-17) | 20250925 | vs17 |
| 8.6 | **2026-11-19** | 2028-12-31 | 2030-12-31 | 8.6.1 (2026-12-17) | **20261112** | **vs18** (VS 2026) |

- Support model per php.net: two years of active support, then two more years
  of security fixes.
- 8.2 has been security-only since 2025-01-01 and reaches end of life in 11 days.
- API numbers were read from `Zend/zend_modules.h` inside the lane images
  (`php82-fb3-dev` .. `php86-fb5-dev`), not copied from documentation.

Where PHP 8.6 comes from per platform:

| Platform | Source used by this project | 8.6 state (verified) |
|---|---|---|
| Linux CI | `php:8.6-cli-bookworm` | 8.6.1, **ZTS** build (see 2.9) |
| Linux local lanes | `php:8.6-cli` | 8.6.1, ZTS |
| macOS CI | `brew install php` (unpinned) | 8.6.0 on the runner as of 2026-12-19; the formula moved to 8.6.1 |
| Windows | official ZIPs, `php-windows-builder` | `php-8.6.1-{nts-,}Win32-vs18-x64.zip`, devel pack available, x64 only |

## 2. PHP 8.6 changes checked against this extension

### 2.1 Removed internals APIs (all clear after #775)

| Removed in 8.6 | Replacement | Our state |
|---|---|---|
| `XtOffsetOf()` | `offsetof()` | replaced (#775) |
| `WRONG_PARAM_COUNT` | `zend_wrong_param_count(); RETURN_THROWS();` | replaced (#775) |
| `zval_is_true()` | `zend_is_true()` | replaced (#775) |
| `INI_STR()`, `INI_INT()`, `INI_FLT()`, `INI_BOOL()`, `INI_ORIG_*` | `zend_ini_{string,long,double,bool}_literal()` | `FB_INI_STR`/`FB_INI_INT` shim (#775) |
| `ZVAL_IS_NULL`, `zval_is_true`, `_zval_get_*`, `CHECK_ZVAL_NULL_PATH`, `CHECK_NULL_PATH`, `ZEND_LTOA`, `zval_dtor`, `Z_CONSTANT*`, `Z_COPYABLE*`, `Z_IMMUTABLE*`, `Z_GC_*` | see `UPGRADING.INTERNALS` 1 | not used (0 hits) |
| `zend_copy_parameters_array`, `zend_hash_minmax`, `zend_make_callable`, `zend_exception_save/restore`, `zend_set_hash_symbol`, `zend_save_error_handling`, `zend_parse_parameter`, `zend_is_countable`, `zend_binary_zval_str(n)?cmp` | various | not used (0 hits) |
| `zend_parse_parameters_{none_,}_throw`, `ZEND_PARSE_PARAMS_THROW`, `WRONG_PARAM_COUNT`, `EMPTY_SWITCH_DEFAULT_CASE`, `ZEND_RESULT_CODE`, `OPENBASEDIR_CHECKPATH`, `php_error_docref1/2`, `PHP_HAVE_STREAMS` | various | not used (0 hits) |
| `_php_stream_*` underscore functions | names without underscore | not used (0 hits) |

### 2.2 Changed internals APIs

| Change in 8.6 | Relevance here |
|---|---|
| `zend_object_handlers.offset` is now `size_t` (was `int`) | our handlers assign `offsetof()`; no cast needed |
| `zend_function.arg_info` is always `zend_arg_info *` | we never touch `arg_info` directly |
| by-reference internal returns must call `zend_return_unwrap_ref()` | no by-reference return in our arginfo (0 hits) |
| `zend_forbid_dynamic_call()` requires `ZEND_ACC2_FORBID_DYN_CALLS` | not used |
| `ZSTR_INIT_LITERAL()` accepts string literals only | not used |
| `ZEND_INI_GET_ADDR()` returns `void *` | only used inside `STD_PHP_INI_ENTRY_EX` |
| `zend_ini_string()` returns `const char *` | handled by the `FB_INI_STR` cast (keeps the old `char *` contract) |
| `pdo_column_data.maxlen` is `zend_long` (was `size_t`) | one assignment in `pdo_fbird_stmt.c:391`; builds without warnings |
| PDO inline helpers `php_pdo_{dbh,stmt,row}_fetch_object` no longer defined in `php_pdo_driver.h` (the engine uses `ZEND_CONTAINER_OF` instead) | not used by `pdo_fbird` |
| `_php_error_log()` signature, `php_idate()`, `php_mail()`, `php_verror()`, `php_print_info_htmlhead()` | not used |
| `php_stream_ops` layout | identical to 8.5 (only comments added); our positional initializer in `fbird_blobs.c:143` stays valid |
| ZTS: `AG`/`SCNG` in native `__thread` storage, `ts_free_thread()` for SAPIs | we use the standard `ZEND_TSRMLS_CACHE` / `FBG()` macros; full suite passes on the ZTS 8.6 lane |

### 2.3 Build system

- libtool 2.5.4 (multi-file layout): `phpize` handles it; `scripts/build.sh`
  removes the single `libtool` file, which is no longer the whole story but
  caused no cross-version contamination in the lanes run today (8.6 then 8.5
  then 8.6 in the shared tree).
- macOS: `-undefined dynamic_lookup` replaces `-undefined suppress
  -flat_namespace`. Undefined symbols (PDO core for `pdo_fbird`) now resolve
  under the two-level namespace at load time.
- `--with-pic` is now `--enable-pic`; the old flag is an error. We pass
  neither (0 hits).
- `HAVE_ST_BLOCKS` removed; not used (0 hits).
- Windows: new `CHECK_HEADER()` helper intended to replace
  `CHECK_HEADER_ADD_INCLUDE()`; our `config.w32` uses neither.

### 2.4 run-tests.php

PHP 8.6's `run-tests.php` runs tests in parallel by default (worker count
auto-detected, capped by ASAN/Valgrind at 2). This suite is not isolation-safe:
`tests/clean.inc` drops every leftover test database on each `--CLEAN--` run,
and the PDO path shares one database. First parallel run on the 8.6 lane: 24 of
451 tests failed with cross-test interference. `-j1` is now explicit in
`scripts/test.sh`, `scripts/test-local.sh` and `ci.yml`; 8.2-8.5 accept the
flag and are sequential by default.

`run-tests.php` itself is not tracked: `phpize` copies it into the tree, so the
shared working tree always carries the version of the lane that ran `phpize`
last.

### 2.5 Userland changes (UPGRADING) checked against tests and stubs

Checked with `git grep` over 474 PHP files (tests, stubs, phpstan stubs):

| 8.6 deprecation or BC change | Hits | Note |
|---|---|---|
| `spl_object_hash`, `spl_classes`, `is_double`, `is_long`, `is_integer`, `doubleval`, `strcoll`, `metaphone`, `SORT_LOCALE_STRING` | 0 | |
| `define()` with 3 arguments, `is_a`/`is_subclass_of` with string and `false`, `ReflectionMethod::invoke` on static methods | 0 | |
| identifiers `let`, `is`, `namespace`, `_` | 0 | one comment matched the regex, no real hit |
| `__debugInfo`, `__get`, `__isset`, `__set` | 0 | our classes have no magic members |
| `trim()` now strips form feed | 39 `trim` calls, none rely on `\f` | |
| `usleep()` above `UINT_MAX` is a `ValueError` | 55 calls, largest literal 500000 | |
| `return` inside `finally` | 0 | |
| `unpack()` endianness modifier after a format code | 0 | |
| `http_build_query` / `array_walk` with objects | 0 | |
| `ini_get_all()` extra element | 0 | |
| hard OOM now calls `abort()` (exit 134) | no test asserts the exit code | |

### 2.6 INI and error display (new lever)

- `error_include_args` (new, off by default): when enabled, internal function
  arguments appear in error messages. Stack traces already include arguments
  unless `zend.exception_ignore_args=1`.
- Internal functions redact a parameter marked with `#[\SensitiveParameter]`.
  For handwritten arginfo the marker is a MINIT call:
  `zend_add_parameter_attribute(func, param_index, ZSTR_KNOWN(ZEND_STR_SENSITIVEPARAMETER), 0)`
  (form taken from php-src's generated `pgsql_arginfo.h`).
- We pass credentials as function arguments in `fbird_connect`,
  `fbird_pconnect`, `fbird_service_attach`, `Firebird\Connection::__construct`
  and the service class constructor. None is marked (0 hits for
  `SensitiveParameter`). Not a 8.6 regression, but 8.6 adds one more place
  where those values can surface.

### 2.7 New internals APIs (opportunities, not requirements)

`ZEND_CONTAINER_OF()`, `zend_hash_str_lookup()`, `Z_PARAM_ENUM()`, trait
support for internal classes, `zend_cstr_*` string builders,
`zend_string_ends_with()`, `zend_string_equals_cstr_ci()`, `zval_try_get_double()`,
`C23_ENUM()`, the `<php_io.h>` copy API, the stream errors API and the
`Io\Poll` API. None exists on 8.2-8.5, so anything adopted needs a version
guard like the INI shim.

### 2.8 Userland additions with no impact here

Readonly property defaults, partial function application, `Time\Duration`,
`clamp()`, `SortDirection`, `Io\Poll`, URI builders, stream context options
(keepalive, linger, buffers), session security defaults. None changes the
procedural, OOP or PDO surface of this extension.

### 2.9 Thread-safety default of the official Docker image flipped

From 8.6 on, the unqualified `php:8.6-cli-*` tags are the ZTS build and NTS is
the explicit `php:8.6-nts-*` variant. For 8.2-8.5 it is the other way round
(`-zts-` is the explicit variant). Verified by running `php -v` in the images
and by the docker-library tag list. Consequences:

- The Linux 8.6 lanes (local and CI) test ZTS only. NTS 8.6 is currently
  untested; `php:8.6-nts-bookworm` would be the image for an NTS lane.
- The macOS lane (Homebrew) is NTS, so between macOS and Linux both build
  types see some 8.6 coverage.

### 2.10 Windows

- Official 8.6 builds are compiled with Visual Studio 2026 (VS18); SDK deps
  exist under `downloads.php.net/~windows/php-sdk/deps/vs18/x64/`.
- `php/php-windows-builder` maps 8.6 to vs18 since upstream commits d5102c9
  (VS18 support) and 4556b14 (8.6 added). The SHA pinned in
  `release-windows.yml` (`c49dae50...`, tag `v1` at 1.6.x) predates both: its
  `vs.json` stops at `"8.5": "vs17"`. Building 8.6 on Windows requires bumping
  the pin (current `v1` is 227d3cb9, 1.10.0) and a build host with VS 2026
  Build Tools. Which GitHub runner image carries VS18 is unverified.

## 3. The lowest PHP version in support

### 3.1 Declared floor: 8.2

| Where | Declaration |
|---|---|
| `config.m4:51-63` | hard check, error "requires PHP 8.2 or later" |
| `config.w32:2` | comment only |
| `composer.json`, `stubs/composer.json`, `pdo_fbird/composer.json` | `"php": ">=8.2"`; PHPStan platform pinned to 8.2.0 |
| `AGENTS.md:7`, `CONTRIBUTING.md:8`, `README.md` (badge and nine statements) | "PHP 8.2+" |
| `ci.yml` matrix, `docker/docker-compose.yml` | 8.2 has a full row (3 lanes) |
| `release-linux.yml`, `release-macos.yml`, `release-windows.yml`, `packages-linux.yml`, `windows-smoke.yml` | `'8.2,8.3,8.4,8.5'` |
| `scripts/windows/release-asset-manifest.json`, `scripts/windows-asset-names.sh` | 8.2 = vs16, 16 Windows assets include 8.2 |
| `docker/Dockerfile:12` | release binaries built from source for `8.2.32 8.3.32 8.4.23 8.5.8` |

### 3.2 Empirical: 8.2 works on this branch

Full suite on the `fix/775-php86-compat` branch (2026-12-19, 15-lane matrix):

| Lane | Passed | Failed |
|---|---|---|
| `php82-fb3-dev` | 383 | 0 |
| `php82-dev` | 429 | 0 |
| `php82-fb5-dev` | 430 | 0 |

One 8.2-only code path exists: `fbird_result.c:277` returns DECFLOAT as
strings below 8.3 (`#if PHP_VERSION_ID >= 80300`) and three tests skip on 8.2
for that reason. The guard dates from #472, which blamed a "method dispatch"
crash on PHP 8.2. #779 found the real cause (DecFloat objects freed at the
wrong address, on every PHP version), so the guard may be removable. Not yet
re-tested on 8.2.

### 3.3 Upstream support

php.net still supports 8.2 today, but only with security fixes, and only until
2026-12-31. From 2027-01-01 the lowest PHP version supported by php.net is
8.3. 8.4 drops to security-only on the same day.

### 3.4 Distribution reality (why 8.2 users will not disappear on 2027-01-01)

| Distribution | Default PHP | Consequence for the package channel |
|---|---|---|
| Debian 12 bookworm | 8.2 (`php8.2 8.2.37-1~deb12u1`, packages.debian.org) | `php8.2-firebird` stays installable from Debian's own PHP |
| Debian 13 trixie | 8.4 (`php8.4 8.4.29-1~deb13u1`) | |
| Ubuntu 22.04 | 8.1 | below our floor; README points to third-party repos |
| Ubuntu 24.04 | 8.3 | |
| EL 8/9 (Remi) | module streams; Remi ships `php:remi-8.6` (8.6.0 and 8.6.1 rpms listed) | |
| Alpine | `php84-firebird` only | no `php86` package verified |

Ubuntu and Alpine rows are prior knowledge, not re-verified today.

### 3.5 Decision points (for the maintainer)

1. Keep the floor at 8.2 or move it to 8.3 on 2027-01-01. Cost of keeping: one
   matrix row (3 CI lanes, 3 local lanes) and the #472 guard. Cost of moving:
   Debian 12 users of the stock PHP lose upgrade path.
2. Either way, 8.2 should not be advertised as supported upstream. README
   could state "8.2 works but PHP 8.2 is end of life".
3. Remove the #472 guard after re-testing on 8.2 once #779 is merged.

## 4. Checklist: everything that must change for full PHP 8.6 support

Done in #775 (this branch): compat replacements, Linux CI row, local lanes,
`-j1`, AGENTS.md rules, #779 fix.

Still open:

| Area | Change | Where |
|---|---|---|
| Windows toolchain | bump `php-windows-builder` pin to a vs18-aware SHA; map `8.6 -> vs18` | `release-windows.yml` (6 places), `windows-smoke.yml:125`, `scripts/windows-asset-names.sh:13`, `scripts/windows/release-asset-manifest.json` |
| Windows identity guard | fix the apiMap (8.3, 8.5 wrong; 8.6 missing) and make the guard fail the job | #780 |
| Linux release binaries | add 8.6 to `php_versions` and `docker/Dockerfile` | `release-linux.yml`, `packages-linux.yml`, `docker/Dockerfile:12` |
| macOS release binaries | add 8.6 | `release-macos.yml` |
| Packages | `php8.6-firebird` (deb), `php:remi-8.6` stream (rpm), `php86` (apk) | `packaging/debian/control`, `packaging/rpm`, `packaging/apk` |
| Debian control | build-deps list stops at 8.4 although `php8.5-firebird` is defined | `packaging/debian/control:6` |
| NTS 8.6 lane | `php:8.6-nts-bookworm` | `docker/php/Dockerfile-8.6*`, `ci.yml` |
| Debug 8.6 lane | debug build to enforce arginfo/zpp (the `asan-runtime` gate runs on 8.3 only) | new `Dockerfile-8.6-asan` |
| Static analysis | `.cppcheck` include paths stop at 20240924; `code-quality.yml` compile DB uses the 8.3 headers | `.cppcheck:22-24`, `code-quality.yml:122-207` |
| Docs | README binary matrix still says 8.2-8.5 | `README.md:84-87`, `:171` |
| Tests | three DDL tests skip on 8.2 only because of #472 | after 3.5 (3) |

## 5. Found along the way

| Finding | Issue |
|---|---|
| DecFloat objects never installed their handlers: heap corruption on every PHP version, shutdown SIGSEGV on 8.6 | #779 (fixed in this branch) |
| `FBG(num_links)` under-counts after `fbird_query(FBIRD_CREATE, ...)` | #777 |
| three DDL tests pass `FBIRD_CONNECT_FORCE_NEW` in the `sync` slot | #778 |
| Windows pre-publish identity guard cannot fail; apiMap wrong for 8.3/8.5; v13.3.1 and v13.4.0 published with guard FAILs logged as success | #780 |
| `fbird.max_persistent` limit expression assigns a boolean | #782 |
| credential parameters are not marked `#[\SensitiveParameter]` | #781 |

## 6. Not verified

- Alpine `php86` package availability; Surý repo listing (403 on the index).
- Which GitHub hosted Windows image includes VS 2026 Build Tools.
- Arginfo/zpp conformance on a PHP 8.6 debug build.
- Whether the #472 crash on 8.2 disappears with #779.
- Long-term stability of the ZTS 8.6 lanes (one full-suite run so far, before the #779 fix).
