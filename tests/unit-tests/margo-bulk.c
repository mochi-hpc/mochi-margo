/*
 * (C) 2022 The University of Chicago
 *
 * See COPYRIGHT in top-level directory.
 */
#include <stdio.h>
#include <margo.h>
#include <margo-bulk-util.h>
#include "munit/munit.h"
#include "munit/munit-goto.h"

struct test_context {
    margo_instance_id mid;
    int               flag;
};

static void* test_context_setup(const MunitParameter params[], void* user_data)
{
    (void)params;
    (void)user_data;
    struct test_context* ctx = calloc(1, sizeof(*ctx));

    const char* protocol = munit_parameters_get(params, "protocol");

    ctx->mid = margo_init(protocol, MARGO_SERVER_MODE, 0, 0);
    munit_assert_not_null(ctx->mid);

    return ctx;
}

static void test_context_tear_down(void* fixture)
{
    struct test_context* ctx = (struct test_context*)fixture;
    margo_finalize(ctx->mid);
    free(ctx);
}

#if (HG_VERSION_MAJOR > 2) || (HG_VERSION_MAJOR == 2 && HG_VERSION_MINOR > 1) \
    || (HG_VERSION_MAJOR == 2 && HG_VERSION_MINOR == 1                        \
        && HG_VERSION_PATCH > 0)
static MunitResult test_margo_bulk_create_attr(const MunitParameter params[],
                                               void*                data)
{
    (void)params;
    (void)data;
    int          ret;
    hg_size_t    size;
    void*        buffer = NULL;
    hg_bulk_t    bulk_handle = HG_BULK_NULL;
    struct hg_bulk_attr bulk_attr;

    struct test_context* ctx = (struct test_context*)data;

    size   = 512;
    buffer = calloc(1, 512);
    munit_assert_not_null_goto(buffer, error);
    bulk_attr.mem_type = HG_MEM_TYPE_HOST;

    ret = margo_bulk_create_attr(ctx->mid, 1, &buffer, &size, HG_BULK_READWRITE,
                                 &bulk_attr, &bulk_handle);
    munit_assert_int_goto(ret, ==, 0, error);

    ret = margo_bulk_free(bulk_handle);
    bulk_handle = HG_BULK_NULL;
    munit_assert_int_goto(ret, ==, 0, error);

    free(buffer);
    buffer = NULL;

    return MUNIT_OK;

error:
    margo_bulk_free(bulk_handle);
    free(buffer);
    return MUNIT_FAIL;
}
#endif

static MunitResult test_margo_bulk_create(const MunitParameter params[],
                                          void*                data)
{
    (void)params;
    (void)data;
    int       ret;
    hg_size_t size;
    void*     buffer = NULL;
    hg_bulk_t bulk_handle = HG_BULK_NULL;

    struct test_context* ctx = (struct test_context*)data;

    size   = 512;
    buffer = calloc(1, 512);
    munit_assert_not_null_goto(buffer, error);

    ret = margo_bulk_create(ctx->mid, 1, &buffer, &size, HG_BULK_READWRITE,
                            &bulk_handle);
    munit_assert_int(ret, ==, 0);

    ret = margo_bulk_free(bulk_handle);
    bulk_handle = HG_BULK_NULL;
    munit_assert_int(ret, ==, 0);

    free(buffer);
    buffer = NULL;
    return MUNIT_OK;

error:
    margo_bulk_free(bulk_handle);
    free(buffer);
    return MUNIT_FAIL;
}

#define PT_BUF_SIZE      4096
#define PT_ORIGIN_OFFSET 100
#define PT_LOCAL_OFFSET  200

/* Pulls "size" bytes from one local buffer into another (through the self
 * address) and checks that exactly that range was written. */
static MunitResult
test_margo_bulk_parallel_transfer(const MunitParameter params[], void* data)
{
    (void)params;
    struct test_context* ctx = (struct test_context*)data;

    /* smaller than a chunk, a multiple of it, and not a multiple of it */
    const size_t sizes[]       = {0, 100, 1024, 1000};
    const size_t chunk_size    = 256;
    hg_addr_t    self_addr     = HG_ADDR_NULL;
    hg_bulk_t    origin_handle = HG_BULK_NULL;
    hg_bulk_t    local_handle  = HG_BULK_NULL;
    char*        origin        = malloc(PT_BUF_SIZE);
    char*        local         = malloc(PT_BUF_SIZE);
    void*        origin_ptr    = origin;
    void*        local_ptr     = local;
    hg_size_t    buf_size      = PT_BUF_SIZE;
    hg_return_t  hret;

    munit_assert_not_null(origin);
    munit_assert_not_null(local);
    for (size_t i = 0; i < PT_BUF_SIZE; i++) origin[i] = (char)(i % 127 + 1);

    hret = margo_addr_self(ctx->mid, &self_addr);
    munit_assert_int(hret, ==, HG_SUCCESS);
    hret = margo_bulk_create(ctx->mid, 1, &origin_ptr, &buf_size,
                             HG_BULK_READ_ONLY, &origin_handle);
    munit_assert_int(hret, ==, HG_SUCCESS);
    hret = margo_bulk_create(ctx->mid, 1, &local_ptr, &buf_size,
                             HG_BULK_WRITE_ONLY, &local_handle);
    munit_assert_int(hret, ==, HG_SUCCESS);

    for (size_t s = 0; s < sizeof(sizes) / sizeof(sizes[0]); s++) {
        size_t size = sizes[s];
        memset(local, 0, PT_BUF_SIZE);
        hret = margo_bulk_parallel_transfer(
            ctx->mid, HG_BULK_PULL, self_addr, origin_handle, PT_ORIGIN_OFFSET,
            local_handle, PT_LOCAL_OFFSET, size, chunk_size);
        munit_assert_int(hret, ==, HG_SUCCESS);
        for (size_t i = 0; i < PT_BUF_SIZE; i++) {
            char expected = 0;
            if (i >= PT_LOCAL_OFFSET && i < PT_LOCAL_OFFSET + size)
                expected = origin[i - PT_LOCAL_OFFSET + PT_ORIGIN_OFFSET];
            munit_assert_char(local[i], ==, expected);
        }
    }

    hret = margo_bulk_parallel_transfer(ctx->mid, HG_BULK_PULL, self_addr,
                                        origin_handle, 0, local_handle, 0, 100,
                                        0);
    munit_assert_int(hret, ==, HG_INVALID_PARAM);

    /* the range goes past the end of the buffers: the first chunks are
     * submitted, a later one is rejected, and the error must be returned */
    hret = margo_bulk_parallel_transfer(ctx->mid, HG_BULK_PULL, self_addr,
                                        origin_handle, 0, local_handle, 0,
                                        PT_BUF_SIZE + 1000, 1024);
    munit_assert_int(hret, !=, HG_SUCCESS);

    margo_bulk_free(origin_handle);
    margo_bulk_free(local_handle);
    margo_addr_free(ctx->mid, self_addr);
    free(origin);
    free(local);
    return MUNIT_OK;
}

static char* protocol_params[] = {"na+sm", NULL};

static MunitParameterEnum test_params[]
    = {{"protocol", protocol_params}, {NULL, NULL}};

static MunitTest test_suite_tests[]
    = {{(char*)"/margo_bulk/bulk_create", test_margo_bulk_create,
        test_context_setup, test_context_tear_down, MUNIT_TEST_OPTION_NONE,
        test_params},
#if (HG_VERSION_MAJOR > 2) || (HG_VERSION_MAJOR == 2 && HG_VERSION_MINOR > 1) \
    || (HG_VERSION_MAJOR == 2 && HG_VERSION_MINOR == 1                        \
        && HG_VERSION_PATCH > 0)
       {(char*)"/margo_bulk/bulk_create_attr", test_margo_bulk_create_attr,
        test_context_setup, test_context_tear_down, MUNIT_TEST_OPTION_NONE,
        test_params},
#endif
       {(char*)"/margo_bulk/parallel_transfer",
        test_margo_bulk_parallel_transfer, test_context_setup,
        test_context_tear_down, MUNIT_TEST_OPTION_NONE, test_params},
       {NULL, NULL, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL}};

static const MunitSuite test_suite
    = {(char*)"/margo", test_suite_tests, NULL, 1, MUNIT_SUITE_OPTION_NONE};

int main(int argc, char* argv[MUNIT_ARRAY_PARAM(argc + 1)])
{
    return munit_suite_main(&test_suite, NULL, argc, argv);
}
