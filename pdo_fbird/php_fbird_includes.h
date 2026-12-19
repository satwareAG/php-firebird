/* SPDX-License-Identifier: PHP-3.01
 * SPDX-FileCopyrightText: The PHP Group and contributors (see CREDITS) */

#ifndef PHP_FBIRD_INCLUDES_H
#define PHP_FBIRD_INCLUDES_H

#include <ibase.h>
#ifndef PHP_WIN32
#include <sys/types.h>
#include <unistd.h>
#endif

/* Firebird 3.0+ required; FB_API_VER undefined means a missing or incompatible client library. */
#ifndef FB_API_VER
#error "FB_API_VER is not defined. Firebird 3.0+ client libraries are required."
#endif

/* Compatibility for older Firebird headers (pre-4.0) */
#ifndef isc_tpb_read_consistency
#define isc_tpb_read_consistency 70
#endif

#ifndef isc_dpb_set_bind
#define isc_dpb_set_bind 88
#endif

#ifndef SQLDA_CURRENT_VERSION
#define SQLDA_CURRENT_VERSION SQLDA_VERSION1
#endif

/* PHP version compatibility (#775): PHP 8.6 removed the INI_STR()/INI_INT()
 * aliases (php-src #21146) and zend_ini_string() now returns const char*.
 * FB_INI_STR keeps the pre-8.6 INI_STR() contract (char* to read-only INI
 * storage). Both spellings read the current (non-orig) value; unset entries
 * yield NULL (STR) / 0 (INT). */
#if PHP_VERSION_ID >= 80600
#define FB_INI_STR(name) ((char *) zend_ini_string_literal(name))
#define FB_INI_INT(name) zend_ini_long_literal(name)
#else
#define FB_INI_STR(name) INI_STR(name)
#define FB_INI_INT(name) INI_INT(name)
#endif

/* Maximum TPB (Transaction Parameter Buffer) size.
 * Used by fbird_transaction struct for stored_tpb field (#566). */
#define TPB_MAX_SIZE 2048

/* Metadata identifier length (bytes). FB 4.0+ supports 63 chars (UTF8 = 4 bytes/char) */
#ifndef METADATALENGTH
#	if FB_API_VER >= 40
#		define METADATALENGTH 252 /* 63 characters * 4 bytes (UTF8) */
#	else
#		define METADATALENGTH 31  /* Legacy 31 byte limit */
#	endif
#endif

/* CHECK_LINK macro — shared by firebird.c and fbird_connection.c */
#define CHECK_LINK(link) { if ((link)==NULL) { \
	php_error_docref(NULL, E_WARNING, "A link to the server could not be established"); \
	RETURN_FALSE; } }

#define RESET_ERRMSG do { FBG(errmsg)[0] = '\0'; FBG(sql_code) = 0; memset(FBG(last_status), 0, sizeof(FBG(last_status))); } while (0)

/* Error check helper: Firebird status vectors indicate error when [0]==1 && [1]!=0 */
#define FB_STATUS_ERROR(s) ((s)[0] == 1 && (s)[1] != 0)

#ifdef FBIRD_DEBUG
#define FBDEBUG(a) php_printf("::: %s (%s:%d)\n", a, __FILE__, __LINE__);
#endif

#ifndef FBDEBUG
#define FBDEBUG(a)
#endif

extern int le_link, le_plink, le_trans, le_query, le_blob, le_event;
#if FB_API_VER >= 40
extern int le_batch;
#endif

#define LE_LINK  "Firebird link"
#define LE_PLINK "Firebird persistent link"
#define LE_TRANS "Firebird transaction"
#define LE_EVENT "Firebird event"
#define LE_BLOB  "Firebird blob"
#define LE_QUERY "Firebird query"
#define LE_SVC  "Firebird service manager handle"
#define LE_BATCH "Firebird batch"

#define FBIRD_MSGSIZE 512
#define MAX_ERRMSG (FBIRD_MSGSIZE*2)

#define FB_DEF_DATE_FMT "%Y-%m-%d"
#define FB_DEF_TIME_FMT "%H:%M:%S"

/* this value should never be > USHRT_MAX */
#define FBIRD_BLOB_SEG 4096

ZEND_BEGIN_MODULE_GLOBALS(fbird)
	ISC_STATUS last_status[256];   /* last error status vector for fbird_sqlstate() */
	zend_resource *default_link;
	zend_long num_links, num_persistent;
	char errmsg[MAX_ERRMSG];
	zend_long sql_code;
	zend_long default_trans_params;
	zend_long default_lock_timeout; /* only used together with trans_param FBIRD_LOCK_TIMEOUT */
	zend_long blob_segment_size;    /* configurable BLOB segment size (default: 4096) */
	void *get_master_interface;
	void *master_instance;
	int client_version;
	int client_major_version;
	int client_minor_version;
	pid_t init_pid;                 /* PID at initialization for fork-safety detection */
	int exception_mode;             /* Exception mode: 0=SILENT (default), 1=THROW */
	bool in_mshutdown;         /* Flag: true during MSHUTDOWN to prevent EG() access */
	bool auto_ddl_commit;      /* Issue #566: Transparent DDL commit+restart on explicit tx.
	                            * Default false (BC). When true, fires on ALL DDL regardless
	                            * of open cursors (v13.1.0 behavior for opt-in users). */
ZEND_END_MODULE_GLOBALS(fbird)

ZEND_EXTERN_MODULE_GLOBALS(fbird)

typedef struct {
	struct tr_list *tr_list;
	unsigned short dialect;
	struct event *event_head;
	/* OO API connection wrapper (fb::Connection* from fbc_connect()) */
	void *fbc_connection;
	/* Hash key for connection cache lookup (16-byte MD5).
	 * Used by fbird_close to remove stale cache entries from EG(regular_list).
	 * Fixes: Issue #35 - Heap Use-After-Free in fbird_pconnect */
	char hash_key[16];
	/* PID at connection creation for fork-safety validation.
	 * Fixes: Issue #36 - UAF with pcntl_fork/PHPStan parallel mode */
	pid_t created_pid;
	/* Whether this is a persistent connection (le_plink).
	 * Used by autocommit logic to skip default-tx commit for pconnect
	 * (Issue #294 — cleanup_db() may drop DB before MSHUTDOWN). */
	bool is_persistent;
	/* Per-connection error context (#439). Stored at error time so
	 * fbird_errmsg($link) returns connection-specific errors. */
	char errmsg[1024];
	ISC_STATUS_ARRAY last_status;
} fbird_db_link;

typedef struct {
	unsigned short link_cnt;
	unsigned long affected_rows;
	/* OO API transaction wrapper (fb::Transaction* from fbt_start()) */
	void *fbt_transaction;
	/* Issue #554: True for the default (implicit) transaction created by
	 * _php_fbird_def_trans(). Intended to replace the positional i==0
	 * sentinel head node convention once callers migrate (#554 follow-up).
	 * Until then, the positional convention remains load-bearing.
	 * Only one transaction per connection has this flag. */
	bool is_default;
	/* Issue #566: Open cursor count for gating #540 transparent commit+restart.
	 * Incremented when a SELECT cursor is opened on this transaction,
	 * decremented when the cursor is closed/freed. The #540 commit+restart
	 * only fires when open_cursor_count > 0, preserving transactional DDL
	 * semantics when no cursors are holding metadata locks. */
	unsigned short open_cursor_count;
	/* Issue #566/#540: Stored TPB for transaction restart after commit.
	 * Populated at creation time by fbird_trans_start() / _php_fbird_def_trans().
	 * Used by #540 transparent restart and fbird_release_metadata_locks()
	 * to restore the original isolation level, access mode, etc. */
	unsigned short stored_tpb_len;
	unsigned char stored_tpb[TPB_MAX_SIZE];
	/* Issue #586: set when the last COMMIT|RETAIN actually retained state
	 * (open cursors existed). When the last cursor closes afterwards,
	 * _php_fbird_trans_release_if_idle() transparently hard-commits +
	 * restarts so retained relation locks do not outlive the cursors
	 * that justified retaining them. */
	bool retain_committed;
	/* Issue #594: intrusive registry of live fbird_query back-references.
	 * Queries register at prepare (_php_fbird_prepare) and unregister at
	 * free; every site that efrees this struct calls
	 * _php_fbird_trans_detach_queries() first so no query dtor can read
	 * freed memory (open_cursor_count bookkeeping at request shutdown). */
	struct _fb_query *query_head;
	/* Issue #599: same registry for batch resources holding this tx. */
	struct _fb_batch *batch_head;
	fbird_db_link *db_link[1]; /* last member */
} fbird_transaction;

typedef struct tr_list {
	fbird_transaction *trans;
	struct tr_list *next;
} fbird_tr_list;

typedef struct {
	unsigned short type;
	ISC_QUAD bl_qd;
	/* OO API blob wrapper (fb::BlobWrapper* from fbb_create()/fbb_open()) */
	void *fbb_blob;
} fbird_blob;

typedef struct event {
	fbird_db_link *link;
	zend_resource* link_res;
	ISC_LONG event_id;
	unsigned short event_count;
	char **events;
    unsigned char *event_buffer;  /* Buffer for event registration (isc_que_events) */
    unsigned char *result_buffer; /* Buffer for event results (counts) */
	zval callback;
	void *thread_ctx;
	struct event *event_next;
	enum event_state { NEW, ACTIVE, PENDING_REREGISTER, DEAD } state;
	int needs_reregistration;
	unsigned short buffer_size;
	int callback_count;
	int max_callbacks;
	char *last_fired_event; /* Phase H: name of last event that fired (for Event::getName()) */
	/* Phase 7: OO API event wrapper (fb::EventsWrapper* from fbe_queue())
	 * When non-NULL, events are queued via the modern OO API.
	 * Note: The current polling model continues to use isc_wait_for_event()
	 * for synchronous operation; this field is for future async support. */
	void *fbe_events;
} fbird_event;

#include "fbird_service_types.h"

/* sql variables union
 * used for convert and binding input variables
 */
typedef struct {
	union {
#ifdef SQL_BOOLEAN
		FB_BOOLEAN bval;
#endif
		short sval;
		float fval;
		double dval;        /* Added for SQL_DOUBLE binding */
		ISC_LONG lval;
		ISC_INT64 i64val;   /* Added for SQL_INT64 binding */
		ISC_QUAD qval;
		ISC_TIMESTAMP tsval;
		ISC_DATE dtval;
		ISC_TIME tmval;
#if FB_API_VER >= 40
		ISC_TIMESTAMP_TZ tstzval;
		ISC_TIME_TZ tmtzval;
		FB_DEC16 dec16;
		FB_DEC34 dec34;
		FB_I128 i128;
#endif
	} val;
	short nullind;
} BIND_BUF;

typedef struct {
	ISC_ARRAY_DESC ar_desc;
	ISC_LONG ar_size; /* size of entire array in bytes */
	unsigned short el_type, el_size;
} fbird_array;

typedef struct _fb_query {
    fbird_db_link *link;
    fbird_transaction *trans;
    zend_resource *trans_res;
    zend_resource *res;
    XSQLDA *in_sqlda, *out_sqlda;
    fbird_array *in_array, *out_array;
    unsigned short type, has_more_rows, is_open;
    unsigned short in_array_cnt, out_array_cnt;
    unsigned short dialect;
    char *query;
    ISC_UCHAR statement_type;
    BIND_BUF *bind_buf;
    ISC_SHORT *in_nullind, *out_nullind;
    ISC_USHORT in_fields_count, out_fields_count;
    HashTable *ht_aliases, *ht_ind; // Precomputed for fbird_fetch_*()
    int was_result_once;
    /* Whether this query instance owns the statement handle and must DSQL_drop it
     * in the destructor. Result resources created for SELECT reuse the parent's
     * statement handle and must NOT drop it to avoid invalidating the prepared
     * statement (fixes: tests/006.phpt, tests/bug45373.phpt, etc.). */
    bool owns_stmt_handle;
    /* Parent/children linkage to allow invalidating dependent results when the
     * prepared statement is freed (ensures TypeError on use-after-free, as
     * expected by tests/use_after_free-002.phpt). */
    struct _fb_query *parent;
    struct _fb_query *child_head;
    struct _fb_query *child_next;
    /* Issue #594: transaction-registry membership. trans_reg is the list we
     * are enrolled in (set at prepare, cleared only by unregister/detach -
     * independent of the semantic fb_query->trans backref, which
     * fbird_query_exec.c may NULL to force a default-tx restart). */
    fbird_transaction *trans_reg;
    struct _fb_query *trans_reg_next;
    /* OO API statement wrapper (fb::Statement* from fbs_prepare()) */
    void *fbs_statement;
    void *fbs_resultset;  /* OO API IResultSet* for cursor operations */
    /* OO API message buffer for fetch operations (Phase 12+)
     * These replace XSQLDA-based data transfer when using OO API. */
    void *out_metadata;     /* IMessageMetadata* from fbs_get_output_metadata() */
    void *out_msg_buffer;   /* Message buffer for fetch (allocated based on metadata) */
    unsigned out_msg_length; /* Message buffer size */
    void *in_metadata;      /* IMessageMetadata* for input parameters */
    void *in_msg_buffer;    /* Message buffer for input parameters */
    unsigned in_msg_length; /* Input message buffer size */
} fbird_query;

/**
 * Batch operation wrapper for Firebird 4.0+ IBatch interface.
 * Provides high-performance bulk INSERT operations.
 * (Declared unguarded so fbird_transaction can reference the type; only
 * batch CODE is FB 4.0+.)
 */
typedef struct _fb_batch {
    void *fbbatch_wrapper;    /* OO API batch wrapper (from fbbatch_create()) */
    fbird_transaction *trans; /* Associated transaction (Issue #599 registry) */
    struct _fb_batch *batch_reg_next; /* #599 intrusive registry link */
    fbird_transaction *trans_reg_on;  /* #599 registry we are enrolled in */
    fbird_query *query;       /* Parent prepared statement */
    zend_resource *query_res; /* Strong reference to query resource (Issue #185).
                               * Prevents premature destruction of the IStatement*
                               * when the PHP query variable goes out of scope
                               * before fbird_batch_execute() is called. */
    void *in_metadata;        /* IMessageMetadata for input parameters */
    void *in_msg_buffer;      /* Message buffer for row data */
    unsigned in_msg_length;   /* Message buffer size */
} fbird_batch;

enum php_fbird_option {
	PHP_FBIRD_DEFAULT            = 0,
	PHP_FBIRD_CREATE             = 0,
	/* connection flags */
	PHP_FBIRD_CONNECT_FORCE_NEW  = 2,   /* Force new connection, bypass connection reuse (matches PGSQL_CONNECT_FORCE_NEW) */
	/* fetch flags */
	PHP_FBIRD_FETCH_BLOBS        = 1,
	PHP_FBIRD_FETCH_ARRAYS       = 2,
	PHP_FBIRD_UNIXTIME           = 4,
	PHP_FBIRD_FETCH_DATE_OBJ     = 8,  /* Return DATE/TIME/TIMESTAMP as DateTimeImmutable */
	/* transaction access mode */
	PHP_FBIRD_WRITE              = 1,
	PHP_FBIRD_READ               = 2,
	/* transaction isolation level */
	PHP_FBIRD_CONCURRENCY        = 4,
	PHP_FBIRD_COMMITTED          = 8,
		PHP_FBIRD_REC_NO_VERSION = 32,
		PHP_FBIRD_REC_VERSION    = 64,
	PHP_FBIRD_CONSISTENCY        = 16,
	/* transaction lock resolution */
	PHP_FBIRD_WAIT               = 128,
	PHP_FBIRD_NOWAIT             = 256,
		PHP_FBIRD_LOCK_TIMEOUT   = 512,

	/* Table reservation lock types */
	PHP_FBIRD_LOCK_SHARED        = 1024,
	PHP_FBIRD_LOCK_PROTECTED     = 2048,
	PHP_FBIRD_LOCK_EXCLUSIVE     = 4096, // Not used explicitly in legacy, but good for completeness

	/* Table reservation access types */
	PHP_FBIRD_LOCK_READ          = 8192,
	PHP_FBIRD_LOCK_WRITE         = 16384,

	/* Firebird 4.0+ features */
	PHP_FBIRD_READ_CONSISTENCY   = 32768,

	/* Event timeout return value */
	PHP_FBIRD_EVENT_TIMEOUT      = -2
};

#define FBG(v) ZEND_MODULE_GLOBALS_ACCESSOR(fbird, v)

#if defined(ZTS) && defined(COMPILE_DL_FIREBIRD)
#ifdef __cplusplus
extern "C" {
#endif
ZEND_TSRMLS_CACHE_EXTERN()
#ifdef __cplusplus
}
#endif
#endif

/* jane: fixed #516 - BLOB_ID_LEN was 13 (truncated 32-bit gds_quad_low to 16-bit),
 *       now 17 (8 hex + colon + 8 hex) matching _php_fbird_quad_to_string().
 *       gds_quad_low is ISC_ULONG (32-bit unsigned) per firebird/impl/types_pub.h:194.
 *       BLOB_ID_MASK changed from %x:%hx (16-bit) to %x:%x (full 32-bit).
 *       Old 13-char IDs still parse correctly via _php_fbird_string_to_quad (uses %x:%x).
 *       BLOB_ID_LEN_LEGACY is for backwards-compat length checks in binding paths.
 */
#define BLOB_ID_LEN             17
#define BLOB_ID_LEN_LEGACY      13
#define BLOB_ID_MASK    "%x:%x"

#define BLOB_INPUT      1
#define BLOB_OUTPUT     2

#ifdef PHP_WIN32
// Since we target PHP 8.1+ only, always use modern format
#define LL_MASK "ll"
#define LL_LIT(lit) lit ## I64
typedef void (__stdcall *info_func_t)(char*);
#else
#define LL_MASK "ll"
#define LL_LIT(lit) lit ## ll
typedef void (*info_func_t)(char*);
#endif

extern zend_class_entry *firebird_exception_ce;
extern const zend_function_entry firebird_exception_methods[];

void _php_fbird_error(ISC_STATUS *status);
void _php_fbird_module_error(const char *, ...)
	PHP_ATTRIBUTE_FORMAT(printf,1,2);

/* determine if a resource is a link or transaction handle */
#define PHP_FBIRD_LINK_TRANS(zv, lh, th)                                                    \
		do {                                                                                \
			if (!zv) {                                                                      \
				lh = (fbird_db_link *)zend_fetch_resource2(                                 \
					FBG(default_link), "Firebird link", le_link, le_plink);                \
			} else {                                                                        \
				_php_fbird_get_link_trans(INTERNAL_FUNCTION_PARAM_PASSTHRU, zv, &lh, &th);  \
			}                                                                               \
			if (SUCCESS != _php_fbird_def_trans(lh, &th)) { RETURN_FALSE; }                 \
		} while (0)

int _php_fbird_def_trans(fbird_db_link *fb_link, fbird_transaction **trans);
/* Issue #554: Find the default transaction in a connection's tr_list.
 * Returns the fbird_transaction with is_default == true, or NULL if none exists. */
fbird_transaction *_php_fbird_find_default_trans(fbird_db_link *link);
void _php_fbird_get_link_trans(INTERNAL_FUNCTION_PARAMETERS, zval *link_id,
	fbird_db_link **fb_link, fbird_transaction **trans);

/* provided by fbird_query.c */
void php_fbird_query_minit(INIT_FUNC_ARGS);

/* provided by fbird_blobs.c */
void php_fbird_blobs_minit(INIT_FUNC_ARGS);
int _php_fbird_string_to_quad(char const *id, ISC_QUAD *qd);
zend_string *_php_fbird_quad_to_string(ISC_QUAD const qd);
int _php_fbird_blob_get(zval *return_value, fbird_blob *fb_blob, zend_ulong max_len);
int _php_fbird_blob_add(zval *string_arg, fbird_blob *fb_blob);

/* provided by fbird_events.c */
void php_fbird_events_minit(INIT_FUNC_ARGS);
void _php_fbird_free_event(fbird_event *event);

/* provided by fbird_service.c */
void php_fbird_service_minit(INIT_FUNC_ARGS);

#ifdef __cplusplus
extern "C" {
#endif

void _php_fbird_insert_alias(HashTable *ht, const char *alias);

#ifdef __cplusplus
}
#endif

#ifndef max
#define max(a,b) ((a)>(b)?(a):(b))
#endif


typedef void* (ISC_EXPORT *fb_get_master_interface_t)(void);

/* Resource Type Validation Macros (TypeError Support)
 *
 * These macros provide consistent error handling when wrong resource types
 * are passed to fbird_* functions. In exception mode (FBIRD_EXCEPTION_MODE_THROW),
 * they throw TypeError. Otherwise, they emit E_WARNING for backward compatibility.
 */

/* Helper function prototype - implementation in firebird.c */
const char *_fbird_res_type_name(int type);

/* Validate connection resource (le_link or le_plink).
 * M3: Also accepts Firebird\Connection objects (weak-ref to same resource). */
#define FBIRD_VALIDATE_LINK_EX(zv, argnum, var) do { \
	/* M3 object path: Firebird\Connection accepted alongside resources */ \
	if (Z_TYPE_P(zv) == IS_OBJECT && \
		instanceof_function(Z_OBJCE_P(zv), fbird_connection_ce)) { \
		zend_resource *_cres = fbird_connection_get_resource(Z_OBJ_P(zv)); \
		if (!_cres) { RETURN_FALSE; } \
		var = (fbird_db_link *)_cres->ptr; \
		if (!var) { RETURN_FALSE; } \
		break; \
	} \
	int _res_type = Z_RES_TYPE_P(zv); \
	if (_res_type != le_link && _res_type != le_plink) { \
		if (FBG(exception_mode) == FBIRD_EXCEPTION_MODE_THROW) { \
			zend_argument_type_error(argnum, \
				"must be a Firebird connection resource, %s resource given", \
				_fbird_res_type_name(_res_type)); \
			RETURN_THROWS(); \
		} else { \
			php_error_docref(NULL, E_WARNING, \
				"Argument #%d must be a Firebird connection resource, %s resource given", \
				argnum, _fbird_res_type_name(_res_type)); \
			RETURN_FALSE; \
		} \
	} \
	var = (fbird_db_link *)zend_fetch_resource2_ex(zv, LE_LINK, le_link, le_plink); \
	if (!var) { RETURN_FALSE; } \
} while(0)

/* Validate transaction resource (le_trans).
 * M3: Also accepts Firebird\Transaction objects (weak-ref to same resource). */
#define FBIRD_VALIDATE_TRANS_EX(zv, argnum, var) do { \
	/* M3 object path: Firebird\Transaction accepted alongside resources */ \
	if (Z_TYPE_P(zv) == IS_OBJECT && \
		instanceof_function(Z_OBJCE_P(zv), fbird_transaction_ce)) { \
		zend_resource *_tres = fbird_transaction_get_resource(Z_OBJ_P(zv)); \
		if (!_tres) { RETURN_FALSE; } \
		var = (fbird_transaction *)_tres->ptr; \
		if (!var) { RETURN_FALSE; } \
		break; \
	} \
	int _res_type = Z_RES_TYPE_P(zv); \
	if (_res_type != le_trans) { \
		if (FBG(exception_mode) == FBIRD_EXCEPTION_MODE_THROW) { \
			zend_argument_type_error(argnum, \
				"must be a Firebird transaction resource, %s resource given", \
				_fbird_res_type_name(_res_type)); \
			RETURN_THROWS(); \
		} else { \
			php_error_docref(NULL, E_WARNING, \
				"Argument #%d must be a Firebird transaction resource, %s resource given", \
				argnum, _fbird_res_type_name(_res_type)); \
			RETURN_FALSE; \
		} \
	} \
	var = (fbird_transaction *)zend_fetch_resource_ex(zv, LE_TRANS, le_trans); \
	if (!var) { RETURN_FALSE; } \
} while(0)

/* Validate query/result resource (le_query).
 * M3 Phase G: Also accepts Firebird\ResultSet objects (weak-ref to same resource). */
/* Issue #297: Exported for OOP Statement::execute() to call directly */
int _php_fbird_exec(INTERNAL_FUNCTION_PARAMETERS, fbird_query *fb_query, zval *args, int bind_n);

/* Issue #566: Cursor counter helpers for gating #540 transparent commit+restart.
 * These centralize is_open management to keep open_cursor_count accurate.
 * _php_fbird_cursor_opened: Call when a SELECT cursor is opened on a transaction.
 * _php_fbird_cursor_closed: Call when a SELECT cursor is closed/freed. */
/* Issue #586: lazy release of retained locks (defined in fbird_transaction.c).
 * Best-effort: hard-commits + restarts a retain_committed transaction whose
 * last cursor just closed. Errors are absorbed (state stays as-before-fix). */
void _php_fbird_trans_release_if_idle(fbird_transaction *trans);

/* Issue #594: null out every live fbird_query back-reference to this
 * transaction before the struct is efree'd (link close default-tx efree,
 * le_trans dtor, execute_auto temp-trans paths). */
void _php_fbird_trans_detach_queries(fbird_transaction *trans);
void _php_fbird_trans_reg_query(fbird_transaction *trans, fbird_query *q);
void _php_fbird_trans_unreg_query(fbird_query *q);
void _php_fbird_trans_unreg_batch(struct _fb_batch *b);
/* Issue #583: true when the link's attachment still responds to a ping.
 * After a server-side kill or network drop the client library has already
 * released the client-side transaction proxies - fbt_commit/fbt_free on
 * them is a use-after-free. Guard every transaction cleanup with this. */
bool _php_fbird_link_alive(fbird_db_link *link);
/* Issue #586: hard commit + transparent restart with stored TPB.
 * Returns 0 on success, nonzero on failure. Clears retain_committed on
 * success - every commit-restart site MUST go through this helper so the
 * flag never goes stale (PR #588 review finding: hand-rolled copies in the
 * OOP layer missed the clear and later idle-released uncommitted DML).
 * Shared by fbird_release_metadata_locks(), _php_fbird_trans_end() and
 * Firebird\Transaction::releaseMetadataLocks(). */
int _php_fbird_trans_commit_restart(fbird_transaction *trans, ISC_STATUS_ARRAY status);
int _php_fbird_trans_rollback_restart(fbird_transaction *trans, ISC_STATUS_ARRAY status);
/* driver#201: restart a transaction whose underlying handle was already
 * ended (fbt_transaction == NULL) from its stored TPB. Ping-guards the
 * attachment (Issue #583) - dead links return nonzero without touching
 * client-side proxies. Shared tail of _php_fbird_trans_commit_restart()
 * and the _php_fbird_trans_end() self-heal path. Returns 0 on success. */
int _php_fbird_trans_restart_from_tpb(fbird_transaction *trans, ISC_STATUS_ARRAY status);
static inline void _php_fbird_cursor_opened(fbird_query *fb_query) {
	/* Issue #586: idempotent - the SELECT execute path historically calls
	 * this twice on the child result (open + "inherited state" re-mark);
	 * an unconditional increment double-counted and open_cursor_count
	 * never reached 0 again, breaking #566 gating and the #586 lazy
	 * release. is_open guards exactly like _php_fbird_cursor_closed. */
	if (!fb_query->is_open) {
		fb_query->is_open = 1;
		if (fb_query->trans) {
			fb_query->trans->open_cursor_count++;
		}
	}
}
static inline void _php_fbird_cursor_closed(fbird_query *fb_query) {
	if (fb_query->is_open && fb_query->trans && fb_query->trans->open_cursor_count > 0) {
		fb_query->trans->open_cursor_count--;
		/* Issue #586: last cursor gone - if a prior commit_ret retained
		 * locks for this cursor, release them now (transparent restart) */
		if (fb_query->trans->open_cursor_count == 0) {
			_php_fbird_trans_release_if_idle(fb_query->trans);
		}
	}
	fb_query->is_open = 0;
}

#define FBIRD_VALIDATE_QUERY_EX(zv, argnum, var) do { \
	/* M3 object path: Firebird\ResultSet accepted alongside resources */ \
	if (Z_TYPE_P(zv) == IS_OBJECT && \
		instanceof_function(Z_OBJCE_P(zv), fbird_resultset_ce)) { \
		zend_resource *_qres = fbird_resultset_get_resource(Z_OBJ_P(zv)); \
		if (!_qres) { RETURN_FALSE; } \
		var = (fbird_query *)_qres->ptr; \
		if (!var) { \
			if (FBG(exception_mode) == FBIRD_EXCEPTION_MODE_THROW) { \
				zend_argument_type_error(argnum, \
					"must be a valid (non-freed) Firebird query/result resource or Firebird\\ResultSet"); \
				RETURN_THROWS(); \
			} \
			php_error_docref(NULL, E_WARNING, \
				"Argument #%d must be a valid (non-freed) Firebird query/result resource or Firebird\\ResultSet", \
				argnum); \
			RETURN_FALSE; \
		} \
		break; \
	} \
	/* Issue #297: Firebird\Statement (from fbird_prepare/ex) accepted */ \
	if (Z_TYPE_P(zv) == IS_OBJECT && \
		instanceof_function(Z_OBJCE_P(zv), fbird_statement_ce)) { \
		zend_resource *_qres = fbird_statement_get_resource(Z_OBJ_P(zv)); \
		if (!_qres) { RETURN_FALSE; } \
		var = (fbird_query *)_qres->ptr; \
		if (!var) { \
			if (FBG(exception_mode) == FBIRD_EXCEPTION_MODE_THROW) { \
				zend_argument_type_error(argnum, \
					"must be a valid (non-freed) Firebird query resource or Firebird\\Statement"); \
				RETURN_THROWS(); \
			} \
			php_error_docref(NULL, E_WARNING, \
				"Argument #%d must be a valid (non-freed) Firebird query resource or Firebird\\Statement", \
				argnum); \
			RETURN_FALSE; \
		} \
		break; \
	} \
	/* Must be IS_RESOURCE - anything else (object, array, etc.) is a type error */ \
	if (Z_TYPE_P(zv) != IS_RESOURCE) { \
		if (FBG(exception_mode) == FBIRD_EXCEPTION_MODE_THROW) { \
			zend_argument_type_error(argnum, \
				"must be a Firebird query/result resource, %s given", \
				zend_get_type_by_const(Z_TYPE_P(zv))); \
			RETURN_THROWS(); \
		} else { \
			php_error_docref(NULL, E_WARNING, \
				"Argument #%d must be a Firebird query/result resource, %s given", \
				argnum, zend_get_type_by_const(Z_TYPE_P(zv))); \
			RETURN_FALSE; \
		} \
	} \
	int _res_type = Z_RES_TYPE_P(zv); \
	if (_res_type != le_query) { \
		if (FBG(exception_mode) == FBIRD_EXCEPTION_MODE_THROW) { \
			zend_argument_type_error(argnum, \
				"must be a Firebird query/result resource, %s resource given", \
				_fbird_res_type_name(_res_type)); \
			RETURN_THROWS(); \
		} else { \
			php_error_docref(NULL, E_WARNING, \
				"Argument #%d must be a Firebird query/result resource, %s resource given", \
				argnum, _fbird_res_type_name(_res_type)); \
			RETURN_FALSE; \
		} \
	} \
	var = (fbird_query *)zend_fetch_resource_ex(zv, LE_QUERY, le_query); \
	if (!var) { RETURN_FALSE; } \
} while(0)

/* Validate blob resource (le_blob).
 * M3 Phase G: Also accepts Firebird\Blob objects (weak-ref to same resource). */
#define FBIRD_VALIDATE_BLOB_EX(zv, argnum, var) do { \
	/* M3 object path: Firebird\Blob accepted alongside resources */ \
	if (Z_TYPE_P(zv) == IS_OBJECT && \
		instanceof_function(Z_OBJCE_P(zv), fbird_blob_ce)) { \
		zend_resource *_bres = fbird_blob_get_resource(Z_OBJ_P(zv)); \
		if (!_bres) { RETURN_FALSE; } \
		var = (fbird_blob *)_bres->ptr; \
		if (!var) { \
			if (FBG(exception_mode) == FBIRD_EXCEPTION_MODE_THROW) { \
				zend_argument_type_error(argnum, \
					"must be a valid (non-freed) Firebird blob resource or Firebird\\Blob"); \
				RETURN_THROWS(); \
			} \
			php_error_docref(NULL, E_WARNING, \
				"Argument #%d must be a valid (non-freed) Firebird blob resource or Firebird\\Blob", \
				argnum); \
			RETURN_FALSE; \
		} \
		break; \
	} \
	/* Must be IS_RESOURCE - anything else is a type error */ \
	if (Z_TYPE_P(zv) != IS_RESOURCE) { \
		if (FBG(exception_mode) == FBIRD_EXCEPTION_MODE_THROW) { \
			zend_argument_type_error(argnum, \
				"must be a Firebird blob resource, %s given", \
				zend_get_type_by_const(Z_TYPE_P(zv))); \
			RETURN_THROWS(); \
		} else { \
			php_error_docref(NULL, E_WARNING, \
				"Argument #%d must be a Firebird blob resource, %s given", \
				argnum, zend_get_type_by_const(Z_TYPE_P(zv))); \
			RETURN_FALSE; \
		} \
	} \
	int _res_type_b = Z_RES_TYPE_P(zv); \
	if (_res_type_b != le_blob) { \
		if (FBG(exception_mode) == FBIRD_EXCEPTION_MODE_THROW) { \
			zend_argument_type_error(argnum, \
				"must be a Firebird blob resource, %s resource given", \
				_fbird_res_type_name(_res_type_b)); \
			RETURN_THROWS(); \
		} else { \
			php_error_docref(NULL, E_WARNING, \
				"Argument #%d must be a Firebird blob resource, %s resource given", \
				argnum, _fbird_res_type_name(_res_type_b)); \
			RETURN_FALSE; \
		} \
	} \
	var = (fbird_blob *)zend_fetch_resource_ex(zv, LE_BLOB, le_blob); \
	if (!var) { RETURN_FALSE; } \
} while(0)

/* Validate event handle (le_event resource OR Firebird\Event object).
 * M3 Phase H: Firebird\Event objects own fbird_event* directly (no resource indirection).
 * Callers must #include "fbird_classes.h" before using this macro. */
#define FBIRD_VALIDATE_EVENT_EX(zv, argnum, var) do { \
	if (Z_TYPE_P(zv) == IS_OBJECT && \
		instanceof_function(Z_OBJCE_P(zv), fbird_event_ce)) { \
		(var) = fbird_event_get_ptr(Z_OBJ_P(zv)); \
		if (!(var) || (var)->state == DEAD) { \
			zend_argument_type_error((argnum), \
				"must be a valid (non-freed) Firebird\\Event"); \
			RETURN_THROWS(); \
		} \
		break; \
	} \
	if (Z_TYPE_P(zv) != IS_RESOURCE) { \
		zend_argument_type_error((argnum), \
			"must be of type Firebird\\Event or resource"); \
		RETURN_THROWS(); \
	} \
	(var) = (fbird_event *)zend_fetch_resource_ex((zv), LE_EVENT, le_event); \
	if (!(var)) { RETURN_FALSE; } \
} while (0)

#endif /* PHP_FBIRD_INCLUDES_H */
