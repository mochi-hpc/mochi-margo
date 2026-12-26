
#include <stdlib.h>
#include <json-c/json.h>
#include <margo.h>
#include <margo-monitoring.h>
#include "munit/munit.h"

static void* test_context_setup(const MunitParameter params[], void* user_data)
{
    (void) params;
    (void) user_data;
    return NULL;
}

static void test_context_tear_down(void *data)
{
    (void)data;
}

static MunitResult add_pool_from_json(const MunitParameter params[], void* data)
{
    (void)params;
    (void)data;

    margo_instance_id mid = margo_init("na+sm", MARGO_SERVER_MODE, 1, 4);
    munit_assert_not_null(mid);

    hg_return_t ret;

    // add a pool from a JSON string
    struct margo_pool_info pool_info = {0};
    const char* pool_desc = "{\"name\":\"my_pool\", \"kind\":\"fifo_wait\", \"access\": \"mpmc\"}";
    ret = margo_add_pool_from_json(mid, pool_desc, &pool_info);
    munit_assert_int(ret, ==, HG_SUCCESS);
    munit_assert_int(pool_info.index, ==, 3);
    munit_assert_string_equal(pool_info.name, "my_pool");
    munit_assert_not_null(pool_info.pool);

    // search for it by index
    struct margo_pool_info pool_info2 = {0};
    ret = margo_find_pool(mid, pool_info.index, &pool_info2);
    munit_assert_int(ret, ==, HG_SUCCESS);
    munit_assert_int(pool_info2.index, ==, pool_info.index);
    munit_assert_string_equal(pool_info2.name, pool_info.name);
    munit_assert_ptr_equal(pool_info2.pool, pool_info.pool);

    // search for it by name
    memset(&pool_info2, 0, sizeof(pool_info2));
    ret = margo_find_pool(mid, pool_info.name, &pool_info2);
    munit_assert_int(ret, ==, HG_SUCCESS);
    munit_assert_int(pool_info2.index, ==, pool_info.index);
    munit_assert_string_equal(pool_info2.name, pool_info.name);
    munit_assert_ptr_equal(pool_info2.pool, pool_info.pool);

    // search for it by handle
    memset(&pool_info2, 0, sizeof(pool_info2));
    ret = margo_find_pool(mid, pool_info.pool, &pool_info2);
    munit_assert_int(ret, ==, HG_SUCCESS);
    munit_assert_int(pool_info2.index, ==, pool_info.index);
    munit_assert_string_equal(pool_info2.name, pool_info.name);
    munit_assert_ptr_equal(pool_info2.pool, pool_info.pool);

    // add a pool with an invalid JSON
    ret = margo_add_pool_from_json(mid, pool_desc, &pool_info);
    munit_assert_int(ret, ==, HG_INVALID_ARG);

    // add a pool with a name already in use (reuse pool_desc)
    ret = margo_add_pool_from_json(mid, pool_desc, &pool_info);
    munit_assert_int(ret, ==, HG_INVALID_ARG);

    // add a pool without a name (name will be generated)
    ret = margo_add_pool_from_json(mid, "{}", &pool_info);
    munit_assert_int(ret, ==, HG_SUCCESS);
    munit_assert_string_equal(pool_info.name, "__pool_4__");

    // add a pool with a NULL config (should be equivalent to {})
    ret = margo_add_pool_from_json(mid, NULL, &pool_info);
    munit_assert_int(ret, ==, HG_SUCCESS);
    munit_assert_string_equal(pool_info.name, "__pool_5__");

    margo_finalize(mid);
    return MUNIT_OK;
}

static MunitResult add_pool_external(const MunitParameter params[], void* data)
{
    (void)params;
    (void)data;

    margo_instance_id mid = margo_init("na+sm", MARGO_SERVER_MODE, 1, 4);
    munit_assert_not_null(mid);

    // create pool
    ABT_pool my_pool = ABT_POOL_NULL;
    int r = ABT_pool_create_basic(ABT_POOL_FIFO, ABT_POOL_ACCESS_MPMC, ABT_FALSE, &my_pool);
    munit_assert_int(r, ==, ABT_SUCCESS);

    hg_return_t ret;

    // add an external pool
    struct margo_pool_info pool_info = {0};
    ret = margo_add_pool_external(mid, "my_pool", my_pool, true, &pool_info);
    munit_assert_int(ret, ==, HG_SUCCESS);
    munit_assert_int(pool_info.index, ==, 3);
    munit_assert_string_equal(pool_info.name, "my_pool");
    munit_assert_ptr_equal(pool_info.pool, my_pool);

    // search for it by index
    struct margo_pool_info pool_info2 = {0};
    ret = margo_find_pool(mid, pool_info.index, &pool_info2);
    munit_assert_int(ret, ==, HG_SUCCESS);
    munit_assert_int(pool_info2.index, ==, pool_info.index);
    munit_assert_string_equal(pool_info2.name, pool_info.name);
    munit_assert_ptr_equal(pool_info2.pool, pool_info.pool);

    // search for it by name
    memset(&pool_info2, 0, sizeof(pool_info2));
    ret = margo_find_pool(mid, pool_info.name, &pool_info2);
    munit_assert_int(ret, ==, HG_SUCCESS);
    munit_assert_int(pool_info2.index, ==, pool_info.index);
    munit_assert_string_equal(pool_info2.name, pool_info.name);
    munit_assert_ptr_equal(pool_info2.pool, pool_info.pool);

    // search for it by handle
    memset(&pool_info2, 0, sizeof(pool_info2));
    ret = margo_find_pool(mid, pool_info.pool, &pool_info2);
    munit_assert_int(ret, ==, HG_SUCCESS);
    munit_assert_int(pool_info2.index, ==, pool_info.index);
    munit_assert_string_equal(pool_info2.name, pool_info.name);
    munit_assert_ptr_equal(pool_info2.pool, pool_info.pool);

    // try to add the same handle with a different name
    ret = margo_add_pool_external(mid, "my_pool2", my_pool, true, &pool_info);
    munit_assert_int(ret, ==, HG_INVALID_ARG);

    // create second pool
    ABT_pool my_pool2 = ABT_POOL_NULL;
    r = ABT_pool_create_basic(ABT_POOL_FIFO, ABT_POOL_ACCESS_MPMC, ABT_FALSE, &my_pool2);
    munit_assert_int(r, ==, ABT_SUCCESS);

    // try to add it with a name that exists
    ret = margo_add_pool_external(mid, "my_pool", my_pool2, true, &pool_info);
    munit_assert_int(ret, ==, HG_INVALID_ARG);

    // since my_pool2 hasn't been associated with any ES, we should free it manually
    ABT_pool_free(&my_pool2);

    margo_finalize(mid);
    return MUNIT_OK;
}

DECLARE_MARGO_RPC_HANDLER(rpc_ult)
static void rpc_ult(hg_handle_t handle)
{
    margo_respond(handle, NULL);
    margo_destroy(handle);
}
DEFINE_MARGO_RPC_HANDLER(rpc_ult)

static void my_ult(void* data)
{
    (void)data;
}

static MunitResult remove_pool(const MunitParameter params[], void* data)
{
    (void)params;
    (void)data;

    margo_instance_id mid = margo_init("na+sm", MARGO_SERVER_MODE, 1, 4);
    munit_assert_not_null(mid);

    hg_return_t ret;

    ABT_pool handler_pool = ABT_POOL_NULL;
    margo_get_handler_pool(mid, &handler_pool);

    // note: because pools need to not be attached to any ES to be removed,
    // we can't just act on the pools created by margo_init. We will have
    // to create a few pools attached to nothing so we can remove them.

    struct margo_pool_info pool_info = {0};

    // add a few pools from a JSON string
    for(unsigned i = 0; i < 4; i++) {
        const char* pool_desc_fmt = "{\"name\":\"my_pool_%u\", \"kind\":\"fifo_wait\", \"access\": \"mpmc\"}";
        char pool_desc[1024];
        sprintf(pool_desc, pool_desc_fmt, i);
        ret = margo_add_pool_from_json(mid, pool_desc, &pool_info);
        munit_assert_int(ret, ==, HG_SUCCESS);
        munit_assert_int(pool_info.index, ==, 3 + i);
    }

    // Get my_pool_0 and register an RPC handler with it
    ret = margo_find_pool(mid, "my_pool_0", &pool_info);
    munit_assert_int(ret, ==, HG_SUCCESS);
    hg_id_t id0 = MARGO_REGISTER_PROVIDER(mid, "rpc_0", void, void, rpc_ult, 42, pool_info.pool);

    // Get my_pool_1 and register an RPC handler with it
    ret = margo_find_pool(mid, "my_pool_1", &pool_info);
    munit_assert_int(ret, ==, HG_SUCCESS);
    hg_id_t id1 = MARGO_REGISTER_PROVIDER(mid, "rpc_1", void, void, rpc_ult, 42, pool_info.pool);

    int num_pools = margo_get_num_pools(mid);
    munit_assert_int(num_pools, ==, 7);

    // failing case: removing by invalid index
    ret = margo_remove_pool(mid, num_pools);
    munit_assert_int(ret, !=, HG_SUCCESS);

    // failing case: removing by invalid name
    ret = margo_remove_pool(mid, "invalid");
    munit_assert_int(ret, !=, HG_SUCCESS);

    // failing case: removing by invalid ABT_pool
    ret = margo_remove_pool(mid, (ABT_pool)(0x1234));
    munit_assert_int(ret, !=, HG_SUCCESS);

    // failing case: removing the primary ES's pool
    ret = margo_remove_pool(mid, "__primary__");
    munit_assert_int(ret, !=, HG_SUCCESS);

    // failing case: removing a pool that is still in use by some ES
    ret = margo_remove_pool(mid, "__pool_1__");
    munit_assert_int(ret, !=, HG_SUCCESS);

    // check that we can access my_pool_1
    ret = margo_find_pool(mid, "my_pool_1", &pool_info);
    munit_assert_int(ret, ==, HG_SUCCESS);

    // failing case: removing my_pool_1 not allowed because rpc_1 registered with it
    ret = margo_remove_pool(mid, "my_pool_1");
    munit_assert_int(ret, !=, HG_SUCCESS);

    // deregister rpc_1 should make it possible to then remove my_pool_1
    margo_deregister(mid, id1);

    // unless we refincr it before :-)
    ret = margo_pool_ref_incr(mid, "my_pool_1");
    munit_assert_int(ret, ==, HG_SUCCESS);

    // check the ref count
    unsigned refcount = 1234;
    ret = margo_pool_ref_count(mid, "my_pool_1", &refcount);
    munit_assert_int(ret, ==, HG_SUCCESS);
    munit_assert_int(refcount, ==, 1);

    // failing case: remove my_pool_1 by name
    ret = margo_remove_pool(mid, "my_pool_1");
    munit_assert_int(ret, ==, HG_PERMISSION);

    // decref the pool
    ret = margo_pool_release(mid, "my_pool_1");
    munit_assert_int(ret, ==, HG_SUCCESS);

    // remove my_pool_1 by name
    ret = margo_remove_pool(mid, "my_pool_1");
    munit_assert_int(ret, ==, HG_SUCCESS);

    // check the number of pools again
    num_pools = margo_get_num_pools(mid);
    munit_assert_int(num_pools, ==, 6);

    // check that my_pool_1 is no longer present
    ret = margo_find_pool(mid, "my_pool_1", &pool_info);
    munit_assert_int(ret, !=, HG_SUCCESS);

    // check that we can access my_pool_2
    ret = margo_find_pool(mid, "my_pool_2", &pool_info);
    munit_assert_int(ret, ==, HG_SUCCESS);

    // failing case: put a ULT in my_pool_2 and try to remove the pool
    // Note: because my_pool_2 isn't used by any ES, the thread isn't
    // going to start executing, so we then need to transfer the content
    // of my_pool_2 into a pool that will actually be able to run the work.
    ABT_thread_create(pool_info.pool, my_ult, NULL, ABT_THREAD_ATTR_NULL, NULL);
    ret = margo_remove_pool(mid, pool_info.index);
    munit_assert_int(ret, ==, HG_PERMISSION);

    ret = margo_transfer_pool_content(pool_info.pool, handler_pool);
    munit_assert_int(ret, ==, HG_SUCCESS);

    // remove my_pool_2 by index
    ret = margo_remove_pool(mid, pool_info.index);
    munit_assert_int(ret, ==, HG_SUCCESS);

    // check the number of pools again
    num_pools = margo_get_num_pools(mid);
    munit_assert_int(num_pools, ==, 5);

    // check that my_pool_2 is no longer present
    ret = margo_find_pool(mid, "my_pool_2", &pool_info);
    munit_assert_int(ret, !=, HG_SUCCESS);

    // check that we can access my_pool_3
    ret = margo_find_pool(mid, "my_pool_3", &pool_info);
    munit_assert_int(ret, ==, HG_SUCCESS);

    // increment the refcount of my_pool_3 by index
    ret = margo_pool_ref_incr(mid, pool_info.index);
    munit_assert_int(ret, ==, HG_SUCCESS);

    // check the ref count
    ret = margo_pool_ref_count(mid, pool_info.index, &refcount);
    munit_assert_int(ret, ==, HG_SUCCESS);
    munit_assert_int(refcount, ==, 1);

    // failing case: remove my_pool_3 by index
    ret = margo_remove_pool(mid, pool_info.index);
    munit_assert_int(ret, ==, HG_PERMISSION);

    // decrement the refcount of my_pool_3 by index
    ret = margo_pool_release(mid, pool_info.index);
    munit_assert_int(ret, ==, HG_SUCCESS);

    // remove my_pool_3 by index
    ret = margo_remove_pool(mid, pool_info.index);
    munit_assert_int(ret, ==, HG_SUCCESS);

    // check the number of pools again
    num_pools = margo_get_num_pools(mid);
    munit_assert_int(num_pools, ==, 4);

    // check that my_pool_3 is no longer present
    ret = margo_find_pool(mid, "my_pool_3", &pool_info);
    munit_assert_int(ret, !=, HG_SUCCESS);

    // check that we can access my_pool_0
    ret = margo_find_pool(mid, "my_pool_0", &pool_info);
    munit_assert_int(ret, ==, HG_SUCCESS);

    // failing case: cannot removing my_pool_0 because it is used by rpc_0
    ret = margo_remove_pool(mid, pool_info.pool);
    munit_assert_int(ret, !=, HG_SUCCESS);

    // move rpc_0 to another pool (__pool_1__, which is the default handler pool)
    // so we can remove my_pool_0
    margo_rpc_set_pool(mid, id0, handler_pool);

    // increase the refcount
    ret = margo_pool_ref_incr(mid, pool_info.pool);
    munit_assert_int(ret, ==, HG_SUCCESS);

    // failing: remove it by handle
    ret = margo_remove_pool(mid, pool_info.pool);
    munit_assert_int(ret, ==, HG_PERMISSION);

    // decrease the refcount
    ret = margo_pool_release(mid, pool_info.pool);
    munit_assert_int(ret, ==, HG_SUCCESS);

    // remove it by handle
    ret = margo_remove_pool(mid, pool_info.pool);
    munit_assert_int(ret, ==, HG_SUCCESS);

    // check the number of pools again
    num_pools = margo_get_num_pools(mid);
    munit_assert_int(num_pools, ==, 3);

    // check that my_pool_0 is no longer present
    ret = margo_find_pool(mid, "my_pool_0", &pool_info);
    munit_assert_int(ret, !=, HG_SUCCESS);

    margo_finalize(mid);
    return MUNIT_OK;
}
static MunitResult add_xstream_from_json(const MunitParameter params[], void* data)
{
    (void)params;
    (void)data;

    margo_instance_id mid = margo_init("na+sm", MARGO_SERVER_MODE, 1, 4);
    munit_assert_not_null(mid);

    hg_return_t ret;

    // add an xstream from a JSON string
    struct margo_xstream_info xstream_info = {0};
    const char* xstream_desc = "{\"name\":\"my_es\", \"scheduler\":{\"pools\":[\"__pool_1__\"]}}";
    ret = margo_add_xstream_from_json(mid, xstream_desc, &xstream_info);
    munit_assert_int(ret, ==, HG_SUCCESS);
    munit_assert_int(xstream_info.index, ==, 6);
    munit_assert_string_equal(xstream_info.name, "my_es");
    munit_assert_not_null(xstream_info.xstream);

    // search for it by index
    struct margo_xstream_info xstream_info2 = {0};
    ret = margo_find_xstream(mid, xstream_info.index, &xstream_info2);
    munit_assert_int(ret, ==, HG_SUCCESS);
    munit_assert_int(xstream_info2.index, ==, xstream_info.index);
    munit_assert_string_equal(xstream_info2.name, xstream_info.name);
    munit_assert_ptr_equal(xstream_info2.xstream, xstream_info.xstream);

    // search for it by name
    memset(&xstream_info2, 0, sizeof(xstream_info2));
    ret = margo_find_xstream(mid, xstream_info.name, &xstream_info2);
    munit_assert_int(ret, ==, HG_SUCCESS);
    munit_assert_int(xstream_info2.index, ==, xstream_info.index);
    munit_assert_string_equal(xstream_info2.name, xstream_info.name);
    munit_assert_ptr_equal(xstream_info2.xstream, xstream_info.xstream);

    // search for it by handle
    memset(&xstream_info2, 0, sizeof(xstream_info2));
    ret = margo_find_xstream(mid, xstream_info.xstream, &xstream_info2);
    munit_assert_int(ret, ==, HG_SUCCESS);
    munit_assert_int(xstream_info2.index, ==, xstream_info.index);
    munit_assert_string_equal(xstream_info2.name, xstream_info.name);
    munit_assert_ptr_equal(xstream_info2.xstream, xstream_info.xstream);

    // add a xstream with an invalid JSON
    ret = margo_add_xstream_from_json(mid, xstream_desc, &xstream_info);
    munit_assert_int(ret, ==, HG_INVALID_ARG);

    // add a xstream with a name already in use (reuse xstream_desc)
    ret = margo_add_xstream_from_json(mid, xstream_desc, &xstream_info);
    munit_assert_int(ret, ==, HG_INVALID_ARG);

    // add a xstream without a name (name will be generated)
    ret = margo_add_xstream_from_json(mid, "{\"scheduler\":{\"pools\":[\"__pool_1__\"]}}", &xstream_info);
    munit_assert_int(ret, ==, HG_SUCCESS);
    munit_assert_string_equal(xstream_info.name, "__xstream_7__");

    // add a xstream with a NULL config (not allowed)
    ret = margo_add_xstream_from_json(mid, NULL, &xstream_info);
    munit_assert_int(ret, ==, HG_INVALID_ARG);

    margo_finalize(mid);
    return MUNIT_OK;
}

static MunitResult add_xstream_external(const MunitParameter params[], void* data)
{
    (void)params;
    (void)data;
    hg_return_t ret;

    margo_instance_id mid = margo_init("na+sm", MARGO_SERVER_MODE, 1, 4);
    munit_assert_not_null(mid);

    // we will need to use pools that are known by Margo
    ABT_pool known_pools[3];
    for(int i = 0; i < 3; i++) {
        struct margo_pool_info pool_info = {0};
        ret = margo_find_pool(mid, i, &pool_info);
        munit_assert_int(ret, ==, HG_SUCCESS);
        known_pools[i] = pool_info.pool;
    }

    // create xstream
    ABT_xstream my_xstream = ABT_XSTREAM_NULL;
    int r = ABT_xstream_create_basic(ABT_SCHED_DEFAULT, 1, &known_pools[2], ABT_SCHED_CONFIG_NULL, &my_xstream);
    munit_assert_int(r, ==, ABT_SUCCESS);

    // add external xstream
    struct margo_xstream_info xstream_info = {0};
    ret = margo_add_xstream_external(mid, "my_xstream", my_xstream, true, &xstream_info);
    munit_assert_int(ret, ==, HG_SUCCESS);
    munit_assert_int(xstream_info.index, ==, 6);
    munit_assert_string_equal(xstream_info.name, "my_xstream");
    munit_assert_ptr_equal(xstream_info.xstream, my_xstream);

    // search for it by index
    struct margo_xstream_info xstream_info2 = {0};
    ret = margo_find_xstream(mid, xstream_info.index, &xstream_info2);
    munit_assert_int(ret, ==, HG_SUCCESS);
    munit_assert_int(xstream_info2.index, ==, xstream_info.index);
    munit_assert_string_equal(xstream_info2.name, xstream_info.name);
    munit_assert_ptr_equal(xstream_info2.xstream, xstream_info.xstream);

    // search for it by name
    memset(&xstream_info2, 0, sizeof(xstream_info2));
    ret = margo_find_xstream(mid, xstream_info.name, &xstream_info2);
    munit_assert_int(ret, ==, HG_SUCCESS);
    munit_assert_int(xstream_info2.index, ==, xstream_info.index);
    munit_assert_string_equal(xstream_info2.name, xstream_info.name);
    munit_assert_ptr_equal(xstream_info2.xstream, xstream_info.xstream);

    // search for it by handle
    memset(&xstream_info2, 0, sizeof(xstream_info2));
    ret = margo_find_xstream(mid, xstream_info.xstream, &xstream_info2);
    munit_assert_int(ret, ==, HG_SUCCESS);
    munit_assert_int(xstream_info2.index, ==, xstream_info.index);
    munit_assert_string_equal(xstream_info2.name, xstream_info.name);
    munit_assert_ptr_equal(xstream_info2.xstream, xstream_info.xstream);

    // try to add the same handle with a different name
    ret = margo_add_xstream_external(mid, "my_xstream2", my_xstream, true, &xstream_info);
    munit_assert_int(ret, ==, HG_INVALID_ARG);

    // create second xstream
    ABT_xstream my_xstream2 = ABT_XSTREAM_NULL;
    r = ABT_xstream_create_basic(ABT_SCHED_DEFAULT, 1, &known_pools[2], ABT_SCHED_CONFIG_NULL, &my_xstream2);
    munit_assert_int(r, ==, ABT_SUCCESS);

    // try to add it with a name that exists
    ret = margo_add_xstream_external(mid, "my_xstream", my_xstream2, true, &xstream_info);
    munit_assert_int(ret, ==, HG_INVALID_ARG);

    // create an xstream with a pool that hasn't been registed and try to add it
    ABT_pool my_pool = ABT_POOL_NULL;
    r = ABT_pool_create_basic(ABT_POOL_FIFO, ABT_POOL_ACCESS_MPMC, ABT_TRUE, &my_pool);
    munit_assert_int(r, ==, ABT_SUCCESS);
    ABT_xstream my_xstream3 = ABT_XSTREAM_NULL;
    r = ABT_xstream_create_basic(ABT_SCHED_PRIO, 1, &my_pool, ABT_SCHED_CONFIG_NULL, &my_xstream3);
    munit_assert_int(r, ==, ABT_SUCCESS);
    ret = margo_add_xstream_external(mid, "my_xstream_3", my_xstream3, true, &xstream_info);
    munit_assert_int(ret, ==, HG_INVALID_ARG);

    // since my_xstream3 hasn't been added, free it manually
    ABT_xstream_join(my_xstream3);
    ABT_xstream_free(&my_xstream3);

    // since my_xstream2 hasn't been added, free it manually
    ABT_xstream_join(my_xstream2);
    ABT_xstream_free(&my_xstream2);

    margo_finalize(mid);
    return MUNIT_OK;
}

static MunitResult remove_xstream(const MunitParameter params[], void* data)
{
    (void)params;
    (void)data;
    hg_return_t ret;

    margo_instance_id mid = margo_init("na+sm", MARGO_SERVER_MODE, 1, 4);
    munit_assert_not_null(mid);

    // note: in this setup, margo has a __primary__ ES and __xstream_X__
    // with X = 1 (progress loop), 2, 3, 4, 5 (RPC xstreams).
    // We should NOT remove __xstream_1__ if we don't want the test to
    // deadlock, but we are safe removing 2, 3, 4, and 5.

    int num_xstreams = margo_get_num_xstreams(mid);
    munit_assert_int(num_xstreams, ==, 6);

    // failing case: removing by invalid index
    ret = margo_remove_xstream(mid, num_xstreams);
    munit_assert_int(ret, !=, HG_SUCCESS);

    // failing case: removing by invalid name
    ret = margo_remove_xstream(mid, "invalid");
    munit_assert_int(ret, !=, HG_SUCCESS);

    // failing case: removing by invalid ABT_xstream
    ret = margo_remove_xstream(mid, (ABT_xstream)(0x1234));
    munit_assert_int(ret, !=, HG_SUCCESS);

    // failing case: removing the primary ES
    ret = margo_remove_xstream(mid, "__primary__");
    munit_assert_int(ret, !=, HG_SUCCESS);

    // check that we can access __xstream_2__
    struct margo_xstream_info xstream_info = {0};
    ret = margo_find_xstream(mid, "__xstream_2__", &xstream_info);
    munit_assert_int(ret, ==, HG_SUCCESS);

    // increment refcount for __xstream_2__ by name
    ret = margo_xstream_ref_incr(mid, "__xstream_2__");
    munit_assert_int(ret, ==, HG_SUCCESS);

    // get the refcount
    unsigned refcount = 1234;
    ret = margo_xstream_ref_count(mid, "__xstream_2__", &refcount);
    munit_assert_int(ret, ==, HG_SUCCESS);
    munit_assert_int(refcount, ==, 1);

    // failing case: remove __xstream_2__ by name (refcount is not 0)
    ret = margo_remove_xstream(mid, "__xstream_2__");
    munit_assert_int(ret, ==, HG_PERMISSION);

    // decrement refcount for __xstream_2__
    ret = margo_xstream_release(mid, "__xstream_2__");
    munit_assert_int(ret, ==, HG_SUCCESS);

    // remove __xstream_2__ by name
    ret = margo_remove_xstream(mid, "__xstream_2__");
    munit_assert_int(ret, ==, HG_SUCCESS);

    // check the number of xstreams again
    num_xstreams = margo_get_num_xstreams(mid);
    munit_assert_int(num_xstreams, ==, 5);

    // check that __xstream_2__ is no longer present
    ret = margo_find_xstream(mid, "__xstream_2__", &xstream_info);
    munit_assert_int(ret, !=, HG_SUCCESS);

    // check that we can access __xstream_4__
    ret = margo_find_xstream(mid, "__xstream_4__", &xstream_info);
    munit_assert_int(ret, ==, HG_SUCCESS);

    // increment the refcount by index
    ret = margo_xstream_ref_incr(mid, xstream_info.index);
    munit_assert_int(ret, ==, HG_SUCCESS);

    // get the refcount by index
    ret = margo_xstream_ref_count(mid, xstream_info.index, &refcount);
    munit_assert_int(ret, ==, HG_SUCCESS);
    munit_assert_int(refcount, ==, 1);

    // failing case: remove __xstream_4__ by index
    ret = margo_remove_xstream(mid, xstream_info.index);
    munit_assert_int(ret, ==, HG_PERMISSION);

    // decrement the refcount by index
    ret = margo_xstream_release(mid, xstream_info.index);
    munit_assert_int(ret, ==, HG_SUCCESS);

    // remove __xstream_4__ by index
    ret = margo_remove_xstream(mid, xstream_info.index);
    munit_assert_int(ret, ==, HG_SUCCESS);

    // check the number of xstreams again
    num_xstreams = margo_get_num_xstreams(mid);
    munit_assert_int(num_xstreams, ==, 4);

    // check that __xstream_4__ is no longer present
    ret = margo_find_xstream(mid, "__xstream_4__", &xstream_info);
    munit_assert_int(ret, !=, HG_SUCCESS);

    // check that we can access __xstream_3__
    ret = margo_find_xstream(mid, "__xstream_3__", &xstream_info);
    munit_assert_int(ret, ==, HG_SUCCESS);

    // increment the refcount
    ret = margo_xstream_ref_incr(mid, xstream_info.xstream);
    munit_assert_int(ret, ==, HG_SUCCESS);

    // get the refcount
    ret = margo_xstream_ref_count(mid, xstream_info.xstream, &refcount);
    munit_assert_int(ret, ==, HG_SUCCESS);
    munit_assert_int(refcount, ==, 1);

    // failing case: remove it by handle
    ret = margo_remove_xstream(mid, xstream_info.xstream);
    munit_assert_int(ret, ==, HG_PERMISSION);

    // decrement the refcount
    ret = margo_xstream_release(mid, xstream_info.xstream);
    munit_assert_int(ret, ==, HG_SUCCESS);

    // remove it by handle
    ret = margo_remove_xstream(mid, xstream_info.xstream);
    munit_assert_int(ret, ==, HG_SUCCESS);

    // check the number of xstreams again
    num_xstreams = margo_get_num_xstreams(mid);
    munit_assert_int(num_xstreams, ==, 3);

    // check that __xstream_3__ is no longer present
    ret = margo_find_xstream(mid, "__xstream_3__", &xstream_info);
    munit_assert_int(ret, !=, HG_SUCCESS);

    margo_finalize(mid);
    return MUNIT_OK;
}

/* "unused_pool" comes before the progress and RPC pools, so removing it makes
 * margo move the last pool into its slot. */
static const char* remove_pool_config
    = "{\"argobots\":{"
      "\"pools\":["
      "{\"name\":\"__primary__\",\"kind\":\"fifo_wait\",\"access\":\"mpmc\"},"
      "{\"name\":\"unused_pool\",\"kind\":\"fifo_wait\",\"access\":\"mpmc\"},"
      "{\"name\":\"progress_pool\",\"kind\":\"fifo_wait\",\"access\":\"mpmc\"},"
      "{\"name\":\"rpc_pool\",\"kind\":\"fifo_wait\",\"access\":\"mpmc\"}"
      "],"
      "\"xstreams\":["
      "{\"name\":\"__primary__\",\"scheduler\":"
      "{\"type\":\"basic_wait\",\"pools\":[\"__primary__\"]}},"
      "{\"name\":\"progress_es\",\"scheduler\":"
      "{\"type\":\"basic_wait\",\"pools\":[\"progress_pool\"]}},"
      "{\"name\":\"rpc_es\",\"scheduler\":"
      "{\"type\":\"basic_wait\",\"pools\":[\"rpc_pool\"]}}"
      "]},"
      "\"progress_pool\":\"progress_pool\","
      "\"rpc_pool\":\"rpc_pool\"}";

static void check_progress_and_rpc_pools(margo_instance_id mid,
                                         ABT_pool          progress_pool,
                                         ABT_pool          rpc_pool)
{
    ABT_pool pool = ABT_POOL_NULL;
    margo_get_progress_pool(mid, &pool);
    munit_assert_ptr_equal(pool, progress_pool);
    margo_get_handler_pool(mid, &pool);
    munit_assert_ptr_equal(pool, rpc_pool);

    /* the configuration must still name the same pools */
    char* config = margo_get_config_opt(mid, MARGO_CONFIG_USE_NAMES);
    munit_assert_not_null(config);
    struct json_object* json = json_tokener_parse(config);
    munit_assert_not_null(json);
    munit_assert_string_equal(
        json_object_get_string(json_object_object_get(json, "progress_pool")),
        "progress_pool");
    munit_assert_string_equal(
        json_object_get_string(json_object_object_get(json, "rpc_pool")),
        "rpc_pool");
    json_object_put(json);
    free(config);
}

static MunitResult remove_pool_before_used_pools(const MunitParameter params[],
                                                 void*                data)
{
    (void)params;
    (void)data;

    struct margo_init_info args = {0};
    args.json_config            = remove_pool_config;
    margo_instance_id mid = margo_init_ext("na+sm", MARGO_SERVER_MODE, &args);
    munit_assert_not_null(mid);

    /* a child instance shares the parent's pools */
    struct margo_init_info child_args = {0};
    child_args.parent_mid             = mid;
    child_args.json_config
        = "{\"progress_pool\":\"progress_pool\",\"rpc_pool\":\"rpc_pool\"}";
    margo_instance_id child
        = margo_init_ext("na+sm", MARGO_SERVER_MODE, &child_args);
    munit_assert_not_null(child);

    ABT_pool progress_pool = ABT_POOL_NULL;
    ABT_pool rpc_pool      = ABT_POOL_NULL;
    margo_get_progress_pool(mid, &progress_pool);
    margo_get_handler_pool(mid, &rpc_pool);

    hg_return_t ret = margo_remove_pool(mid, "unused_pool");
    munit_assert_int(ret, ==, HG_SUCCESS);

    check_progress_and_rpc_pools(mid, progress_pool, rpc_pool);
    check_progress_and_rpc_pools(child, progress_pool, rpc_pool);

    /* RPCs sent to the default handler pool still run */
    hg_id_t     id     = MARGO_REGISTER(mid, "rpc", void, void, rpc_ult);
    hg_addr_t   addr   = HG_ADDR_NULL;
    hg_handle_t handle = HG_HANDLE_NULL;
    ret                = margo_addr_self(mid, &addr);
    munit_assert_int(ret, ==, HG_SUCCESS);
    ret = margo_create(mid, addr, id, &handle);
    munit_assert_int(ret, ==, HG_SUCCESS);
    ret = margo_forward_timed(handle, NULL, 5000.0);
    munit_assert_int(ret, ==, HG_SUCCESS);
    margo_destroy(handle);
    margo_addr_free(mid, addr);

    margo_finalize(child);
    margo_finalize(mid);
    return MUNIT_OK;
}

static void save_dump(void* uargs, const char* json_str, size_t size)
{
    (void)size;
    *(struct json_object**)uargs = json_tokener_parse(json_str);
}

/* Check that every "total_size" sample of a pool is either 0 or expected,
 * and that expected was sampled at least once. */
static void check_pool_series(struct json_object* dump,
                              const char*         pool_name,
                              uint64_t            expected)
{
    struct json_object* series = json_object_object_get(dump, "series");
    struct json_object* pools  = json_object_object_get(series, "pools");
    struct json_object* pool   = json_object_object_get(pools, pool_name);
    munit_assert_not_null(pool);
    struct json_object* samples = json_object_object_get(pool, "total_size");
    bool                found   = false;
    for (size_t i = 0; i < json_object_array_length(samples); i++) {
        uint64_t value
            = json_object_get_uint64(json_object_array_get_idx(samples, i));
        if (value == 0) continue;
        munit_assert_uint64(value, ==, expected);
        found = true;
    }
    munit_assert_true(found);
}

static MunitResult remove_pool_time_series(const MunitParameter params[],
                                           void*                data)
{
    (void)params;
    (void)data;

    struct margo_init_info args = {0};
    args.monitor                = margo_default_monitor;
    args.json_config
        = "{\"monitoring\":{\"config\":{"
          "\"filename_prefix\":\"margo-elasticity\","
          "\"time_series\":{\"time_interval_sec\":0.01}}}}";
    margo_instance_id mid = margo_init_ext("na+sm", MARGO_SERVER_MODE, &args);
    munit_assert_not_null(mid);

    hg_return_t            ret;
    struct margo_pool_info pools[4];
    for (unsigned i = 0; i < 4; i++) {
        char pool_desc[128];
        sprintf(pool_desc, "{\"name\":\"my_pool_%u\",\"access\":\"mpmc\"}", i);
        ret = margo_add_pool_from_json(mid, pool_desc, &pools[i]);
        munit_assert_int(ret, ==, HG_SUCCESS);
    }

    /* no ES runs these pools, so the ULTs stay in them: 1 in my_pool_2 and 2
     * in my_pool_3 */
    ABT_thread_create(pools[2].pool, my_ult, NULL, ABT_THREAD_ATTR_NULL, NULL);
    ABT_thread_create(pools[3].pool, my_ult, NULL, ABT_THREAD_ATTR_NULL, NULL);
    ABT_thread_create(pools[3].pool, my_ult, NULL, ABT_THREAD_ATTR_NULL, NULL);
    margo_thread_sleep(mid, 500);

    ret = margo_remove_pool(mid, "my_pool_1");
    munit_assert_int(ret, ==, HG_SUCCESS);
    margo_thread_sleep(mid, 500);

    struct json_object* dump = NULL;
    ret                      = margo_monitor_dump(mid, save_dump, &dump, false);
    munit_assert_int(ret, ==, HG_SUCCESS);
    munit_assert_not_null(dump);
    check_pool_series(dump, "my_pool_2", 1);
    check_pool_series(dump, "my_pool_3", 2);
    json_object_put(dump);

    /* let the ULTs run so that the pools are empty at finalization */
    ABT_pool handler_pool = ABT_POOL_NULL;
    margo_get_handler_pool(mid, &handler_pool);
    margo_transfer_pool_content(pools[2].pool, handler_pool);
    margo_transfer_pool_content(pools[3].pool, handler_pool);
    margo_thread_sleep(mid, 100);

    margo_finalize(mid);
    return MUNIT_OK;
}

static MunitTest tests[] = {
    { "/add_pool_from_json", add_pool_from_json, test_context_setup, test_context_tear_down, MUNIT_TEST_OPTION_NONE, NULL},
    { "/add_pool_external", add_pool_external, test_context_setup, test_context_tear_down, MUNIT_TEST_OPTION_NONE, NULL},
    { "/remove_pool", remove_pool, test_context_setup, test_context_tear_down, MUNIT_TEST_OPTION_NONE, NULL},
    { "/remove_pool_before_used_pools", remove_pool_before_used_pools, test_context_setup, test_context_tear_down, MUNIT_TEST_OPTION_NONE, NULL},
    { "/remove_pool_time_series", remove_pool_time_series, test_context_setup, test_context_tear_down, MUNIT_TEST_OPTION_NONE, NULL},
    { "/add_xstream_from_json", add_xstream_from_json, test_context_setup, test_context_tear_down, MUNIT_TEST_OPTION_NONE, NULL},
    { "/add_xstream_external", add_xstream_external, test_context_setup, test_context_tear_down, MUNIT_TEST_OPTION_NONE, NULL},
    { "/remove_xstream", remove_xstream, test_context_setup, test_context_tear_down, MUNIT_TEST_OPTION_NONE, NULL},
    { NULL, NULL, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL }
};

static const MunitSuite test_suite = {
    "/margo", tests, NULL, 1, MUNIT_SUITE_OPTION_NONE
};


int main(int argc, char **argv)
{
    return munit_suite_main(&test_suite, NULL, argc, argv);
}
