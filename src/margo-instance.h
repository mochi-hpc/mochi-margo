/*
 * (C) 2020 The University of Chicago
 *
 * See COPYRIGHT in top-level directory.
 */
#ifndef __MARGO_INTERNAL_H
#define __MARGO_INTERNAL_H
#include <assert.h>
#include <stdbool.h>
#include <unistd.h>
#include <errno.h>
#include <abt.h>
#include <stdlib.h>
#include <json-c/json.h>

#include <time.h>
#include <math.h>

#include "margo.h"
#include "margo-timer.h"
#include "margo-config.h"
#include "margo-abt-config.h"
#include "margo-hg-config.h"
#include "margo-abt-macros.h"
#include "margo-logging.h"
#include "margo-monitoring.h"
#include "margo-bulk-util.h"
#include "margo-timer-private.h"
#include "mochi-arena.h"
#include "utlist.h"
#include "uthash.h"

#define MARGO_OWNS_HG_CLASS   0x1
#define MARGO_OWNS_HG_CONTEXT 0x2

struct margo_handle_cache_el; /* defined in margo-handle-cache.c */

struct margo_finalize_cb {
    const void* owner;
    void (*callback)(void*);
    void*                     uargs;
    struct margo_finalize_cb* next;
};

struct margo_timer_list; /* defined in margo-timer.c */

/* Stores the name and rpc id of a registered RPC.  We track this purely for
 * debugging and instrumentation purposes
 */
struct margo_registered_rpc {
    hg_id_t                      id;            /* rpc id */
    char                         func_name[64]; /* string name of rpc */
    struct margo_registered_rpc* next;          /* pointer to next in list */
};

/* Bit layout of margo_instance::shutdown_state */
#define MARGO_FINALIZE_BIT ((uint32_t)0x80000000u)
#define MARGO_PENDING_MASK ((uint32_t)0x7FFFFFFFu)

struct margo_instance {
    /* Parent margo instance, if provided */
    margo_instance_id parent_mid;

    /* Refcount */
    _Atomic unsigned refcount;

    /* Argobots environment */
    struct margo_abt* abt;

    /* Mercury environment */
    struct margo_hg hg;

    /* Progress pool and default handler pool (index from abt.pools) */
    /* handles rather than indices: removing a pool moves other pools around */
    _Atomic ABT_pool progress_pool;
    _Atomic ABT_pool rpc_pool;

    /* internal to margo for this particular instance */
    ABT_thread       hg_progress_tid;
    _Atomic int      hg_progress_shutdown_flag;
    _Atomic unsigned hg_progress_timeout_ub;
    _Atomic unsigned hg_progress_spindown_msec;

    /* "when_needed" progress logic */
    struct {
        bool             flag;
        uint64_t         pending;
        ABT_mutex_memory mutex;
        ABT_cond_memory  cond;
    } progress_when_needed;

    uint16_t num_registered_rpcs; /* number of registered rpc's by all providers
                                     on this instance */
    /* list of rpcs registered on this instance for debugging and profiling
     * purposes */
    struct margo_registered_rpc* registered_rpcs;
    /* serializes RPC registration (explicit via margo_provider_register_name and
     * lazy via margo_provider_iforward_internal) so two threads never register
     * the same id at once. Mercury assumes a single thread edits a given id. */
    ABT_mutex_memory registration_mtx;

    /* control logic for callers waiting on margo to be finalized */
    _Atomic bool              finalize_flag;
    _Atomic int               finalize_refcount;
    ABT_mutex                 finalize_mutex;
    ABT_cond                  finalize_cond;
    struct margo_finalize_cb* finalize_cb;
    struct margo_finalize_cb* prefinalize_cb;
    /* protects the finalize_cb and prefinalize_cb lists against concurrent
       push/pop/top (e.g. several providers being destroyed at once on the same
       instance) and against the finalize-time consumers below */
    ABT_mutex_memory          finalize_cb_mtx;

    /* control logic to prevent margo_finalize from destroying the instance
       while operations are pending. The pending-operation count and the
       finalize-requested flag are packed into a single atomic word so the
       per-RPC hot path needs no lock while keeping the exact atomicity the old
       pending_operations_mtx provided: __margo_internal_incr_pending does
       "increment unless finalizing" as one CAS, and margo_finalize does
       "request finalize and read the count" as one fetch_or. Bit 31 is the
       finalize-requested flag, bits 0..30 are the pending-operation count
       (see MARGO_FINALIZE_BIT / MARGO_PENDING_MASK). */
    _Atomic uint32_t shutdown_state;

    /* control logic for shutting down */
    hg_id_t shutdown_rpc_id;
    bool    enable_remote_shutdown;

    /* control logic for provider identity */
    hg_id_t identity_rpc_id;

    /* timer data */
    struct margo_timer_list* timer_list;

    /* linked list of free hg handles; in-use handles are identified by a
     * back-pointer stored in their margo_handle_data (cache_el), so no
     * separate hash of in-use handles is needed. */
    size_t                        handle_cache_size;
    struct margo_handle_cache_el* free_handle_list;
    ABT_mutex handle_cache_mtx; /* mutex protecting access to the free list */

    /* arenas recycling the per-call structs that the async/callback and
     * server-receive paths would otherwise calloc/free on every operation */
    mochi_arena_t request_arena;     /* margo_request_struct */
    mochi_arena_t handle_data_arena; /* margo_handle_data */

    /* logging */
    struct margo_logger logger;
    margo_log_level     log_level;

    /* monitoring */
    struct margo_monitor* monitor;

    /* some extra stats on progress/trigger calls */
    _Atomic uint64_t num_progress_calls;
    _Atomic uint64_t num_trigger_calls;

    /* callpath tracking */
    ABT_key current_rpc_id_key;

    /* optional diagnostics data tracking */
    int abt_profiling_enabled;

    /* margo plumber policies, if enabled */
    char* plumber_bucket_policy;
    char* plumber_nic_policy;
};

#define MARGO_PROGRESS_POOL(mid) (mid)->progress_pool

#define MARGO_RPC_POOL(mid) (mid)->rpc_pool

typedef enum margo_request_kind {
    MARGO_REQ_EVENTUAL,
    MARGO_REQ_CALLBACK
} margo_request_kind;

struct margo_request_struct {
    margo_timer_t        timer;
    margo_instance_id    mid;
    union {
        hg_handle_t handle;
        hg_op_id_t  bulk_op;
    };
    margo_monitor_data_t monitor_data;
    margo_request_type   type; // forward, respond, or bulk
    margo_request_kind   kind; // callback or eventual
    union {
        struct {
            margo_eventual_t ev;
            hg_return_t      hret;
        } eventual;
        struct {
            void (*cb)(void*, hg_return_t);
            void* uargs;
        } callback;
    };
};

// Data registered to an RPC id with HG_Register_data
struct margo_rpc_data {
    margo_instance_id mid;
    _Atomic(ABT_pool) pool;
    char*             rpc_name;
    hg_proc_cb_t      in_proc_cb;  /* user-provided input proc */
    hg_proc_cb_t      out_proc_cb; /* user-provided output proc */
    void*             user_data;
    void (*user_free_callback)(void*);
};

// Data associated with a handle with HG_Set_data
struct margo_handle_data {
    margo_instance_id mid;
    ABT_pool          pool;
    const char*       rpc_name; /* note: same pointer as in margo_rpc_data,
                                   not the responsibility of the handle to free it */
    hg_proc_cb_t in_proc_cb;    /* user-provided input proc */
    hg_proc_cb_t out_proc_cb;   /* user-provided output proc */
    void*        user_data;
    void (*user_free_callback)(void*);
    margo_monitor_data_t monitor_data;
    /* if this handle came from the instance's handle cache, points back to
     * the cache element wrapping it; NULL for manually-allocated handles.
     * Set once when the cache attaches the data, and used by
     * __margo_handle_cache_put to recycle the handle in O(1) without a lookup. */
    struct margo_handle_cache_el* cache_el;
};

/* Frees a margo_handle_data; installed as the HG_Set_data free callback so
 * Mercury releases it when a handle is destroyed. Exposed so the handle cache
 * can attach pre-allocated data to cached handles with the same callback. */
void __margo_handle_data_free(void* args);

struct lookup_cb_evt {
    hg_return_t hret;
    hg_addr_t   addr;
};

MERCURY_GEN_PROC(margo_shutdown_out_t, ((int32_t)(ret)))

typedef struct {
    hg_handle_t handle;
} margo_forward_timeout_cb_dat;

typedef struct {
    ABT_mutex mutex;
    ABT_cond  cond;
    char      is_asleep;
} margo_thread_sleep_cb_dat;

#define PROGRESS_NEEDED_INCR(__mid__)                                \
    do {                                                             \
        bool notify = false;                                         \
        if ((__mid__)->progress_when_needed.flag) {                  \
            ABT_mutex_lock(ABT_MUTEX_MEMORY_GET_HANDLE(              \
                &(__mid__)->progress_when_needed.mutex));            \
            notify = ++(__mid__)->progress_when_needed.pending == 1; \
            ABT_mutex_unlock(ABT_MUTEX_MEMORY_GET_HANDLE(            \
                &(__mid__)->progress_when_needed.mutex));            \
        }                                                            \
        if (notify) {                                                \
            ABT_cond_signal(ABT_COND_MEMORY_GET_HANDLE(              \
                &(__mid__)->progress_when_needed.cond));             \
        }                                                            \
    } while (0)

#define PROGRESS_NEEDED_DECR(__mid__)                     \
    do {                                                  \
        if ((__mid__)->progress_when_needed.flag) {       \
            ABT_mutex_lock(ABT_MUTEX_MEMORY_GET_HANDLE(   \
                &(__mid__)->progress_when_needed.mutex)); \
            --(__mid__)->progress_when_needed.pending;    \
            ABT_mutex_unlock(ABT_MUTEX_MEMORY_GET_HANDLE( \
                &(__mid__)->progress_when_needed.mutex)); \
        }                                                 \
    } while (0)

#define WAIT_FOR_PROGRESS_TO_BE_NEEDED(__mid__)                             \
    do {                                                                    \
        if ((__mid__)->progress_when_needed.flag) {                         \
            ABT_mutex_lock(ABT_MUTEX_MEMORY_GET_HANDLE(                     \
                &(__mid__)->progress_when_needed.mutex));                   \
            while (!(__mid__)->progress_when_needed.pending) {              \
                ABT_cond_wait(ABT_COND_MEMORY_GET_HANDLE(                   \
                                  &(__mid__)->progress_when_needed.cond),   \
                              ABT_MUTEX_MEMORY_GET_HANDLE(                  \
                                  &(__mid__)->progress_when_needed.mutex)); \
                if (!(__mid__)->progress_when_needed.flag) break;           \
            }                                                               \
            ABT_mutex_unlock(ABT_MUTEX_MEMORY_GET_HANDLE(                   \
                &(__mid__)->progress_when_needed.mutex));                   \
        }                                                                   \
    } while (0)

#define MARGO_TRACE    margo_trace
#define MARGO_DEBUG    margo_debug
#define MARGO_INFO     margo_info
#define MARGO_WARNING  margo_warning
#define MARGO_ERROR    margo_error
#define MARGO_CRITICAL margo_critical

#endif
