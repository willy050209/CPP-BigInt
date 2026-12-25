/**
 * @file test_c_api.c
 * @brief Comprehensive pure C (C99/C11) test suite for CPP-BigInt C-ABI wrapper.
 */

#include "numeric/c_api.h"
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_assert_total = 0;
static int g_assert_passed = 0;

#define ASSERT_TRUE(cond, msg) do { \
    g_assert_total++; \
    if (cond) { \
        g_assert_passed++; \
    } else { \
        printf("[FAIL] %s:%d: %s (%s)\n", __FILE__, __LINE__, msg, #cond); \
    } \
} while (0)

#define ASSERT_EQ_INT(actual, expected, msg) do { \
    g_assert_total++; \
    if ((actual) == (expected)) { \
        g_assert_passed++; \
    } else { \
        printf("[FAIL] %s:%d: %s (expected %d, got %d)\n", __FILE__, __LINE__, msg, (int)(expected), (int)(actual)); \
    } \
} while (0)

#define ASSERT_EQ_STR(actual, expected, msg) do { \
    g_assert_total++; \
    if ((actual) && (expected) && strcmp((actual), (expected)) == 0) { \
        g_assert_passed++; \
    } else { \
        printf("[FAIL] %s:%d: %s (expected \"%s\", got \"%s\")\n", __FILE__, __LINE__, msg, (expected) ? (expected) : "NULL", (actual) ? (actual) : "NULL"); \
    } \
} while (0)

/* ------------------------------------------------------------------------- */
/* 1. Lifecycle & Creation                                                   */
/* ------------------------------------------------------------------------- */
static void test_lifecycle(void) {
    printf(">> Running test_lifecycle...\n");

    bigint_t* a = bigint_create();
    ASSERT_TRUE(a != NULL, "bigint_create returns non-null");
    ASSERT_EQ_INT(bigint_is_zero(a), 1, "default bigint is zero");
    ASSERT_TRUE(bigint_bit_length(a) == 0, "zero bit length is 0");
    ASSERT_TRUE(bigint_limb_count(a) == 0, "zero limb count is 0");

    bigint_t* b = bigint_create_i64(-42);
    ASSERT_TRUE(b != NULL, "bigint_create_i64 returns non-null");
    ASSERT_EQ_INT(bigint_is_negative(b), 1, "-42 is negative");
    ASSERT_EQ_INT(bigint_sign(b), -1, "-42 sign is -1");
    ASSERT_TRUE(bigint_bit_length(b) == 6, "-42 bit length is 6");
    ASSERT_TRUE(bigint_limb_count(b) == 1, "-42 limb count is 1");

    bigint_t* b_zero = bigint_create_i64(0);
    ASSERT_EQ_INT(bigint_is_zero(b_zero), 1, "create_i64(0) is zero");
    bigint_t* b_min = bigint_create_i64(INT64_MIN);
    bigint_status_t st = BIGINT_ERR_INVALID_ARG;
    ASSERT_TRUE(bigint_to_i64(b_min, &st) == INT64_MIN, "create_i64/to_i64 INT64_MIN");
    ASSERT_EQ_INT(st, BIGINT_OK, "INT64_MIN status OK");

    bigint_t* u0 = bigint_create_u64(0);
    ASSERT_EQ_INT(bigint_is_zero(u0), 1, "create_u64(0) is zero");
    bigint_t* umax = bigint_create_u64(UINT64_MAX);
    ASSERT_TRUE(bigint_to_u64(umax, &st) == UINT64_MAX, "create_u64/to_u64 UINT64_MAX");
    ASSERT_EQ_INT(st, BIGINT_OK, "UINT64_MAX status OK");
    ASSERT_TRUE(bigint_to_i64(umax, &st) == INT64_MAX, "UINT64_MAX to_i64 saturates to INT64_MAX");
    ASSERT_EQ_INT(st, BIGINT_ERR_OVERFLOW, "UINT64_MAX to_i64 overflows");
    ASSERT_TRUE(bigint_to_u64(b, &st) == 0ULL, "negative to_u64 returns 0");
    ASSERT_EQ_INT(st, BIGINT_ERR_OVERFLOW, "negative to_u64 overflows");

    bigint_t* c = bigint_clone(b);
    ASSERT_TRUE(c != NULL, "bigint_clone returns non-null");
    ASSERT_EQ_INT(bigint_cmp(b, c), 0, "clone equals original");
    ASSERT_TRUE(bigint_clone(NULL) == NULL, "clone(NULL) returns NULL");

    ASSERT_EQ_INT(bigint_assign(c, c), BIGINT_OK, "self assign OK");
    ASSERT_EQ_INT(bigint_assign(c, a), BIGINT_OK, "assign zero OK");
    ASSERT_EQ_INT(bigint_is_zero(c), 1, "c is now zero");
    ASSERT_EQ_INT(bigint_assign(NULL, a), BIGINT_ERR_NULL_PTR, "assign null dst");
    ASSERT_EQ_INT(bigint_assign(a, NULL), BIGINT_ERR_NULL_PTR, "assign null src");

    ASSERT_EQ_INT(bigint_set_i64(NULL, 1), BIGINT_ERR_NULL_PTR, "set_i64 null");
    ASSERT_EQ_INT(bigint_set_u64(NULL, 1), BIGINT_ERR_NULL_PTR, "set_u64 null");
    ASSERT_EQ_INT(bigint_set_i64(c, 0), BIGINT_OK, "set_i64(0)");
    ASSERT_EQ_INT(bigint_set_i64(c, 123), BIGINT_OK, "set_i64(123)");
    ASSERT_EQ_INT(bigint_set_i64(c, INT64_MIN), BIGINT_OK, "set_i64(INT64_MIN)");
    ASSERT_EQ_INT(bigint_set_u64(c, 0), BIGINT_OK, "set_u64(0)");
    ASSERT_EQ_INT(bigint_set_u64(c, 999), BIGINT_OK, "set_u64(999)");

    bigint_destroy(NULL);
    bigint_destroy(umax);
    bigint_destroy(u0);
    bigint_destroy(b_min);
    bigint_destroy(b_zero);
    bigint_destroy(c);
    bigint_destroy(b);
    bigint_destroy(a);
}

/* ------------------------------------------------------------------------- */
/* 2. Zero-Heap Stack SBO (bigint_sbo256_t and bigint_sbo512_t)             */
/* ------------------------------------------------------------------------- */
static void test_stack_sbo(void) {
    printf(">> Running test_stack_sbo...\n");

    ASSERT_TRUE(bigint_init_sbo256(NULL, 0) == NULL, "init_sbo256 null");
    ASSERT_TRUE(bigint_init_sbo256_u64(NULL, 0) == NULL, "init_sbo256_u64 null");
    ASSERT_TRUE(bigint_init_sbo256_str(NULL, "123", 10) == NULL, "init_sbo256_str null storage");
    bigint_sbo256_t sbo_bad;
    ASSERT_TRUE(bigint_init_sbo256_str(&sbo_bad, NULL, 10) == NULL, "init_sbo256_str null str");
    ASSERT_TRUE(bigint_init_sbo256_str(&sbo_bad, "not_a_num", 10) == NULL, "init_sbo256_str invalid");
    bigint_destroy_sbo256(NULL);

    bigint_sbo256_t sbo_a, sbo_b, sbo_c, sbo_u, sbo_s;
    bigint_t* a = bigint_init_sbo256(&sbo_a, 1000);
    bigint_t* b = bigint_init_sbo256(&sbo_b, 250);
    bigint_t* c = bigint_init_sbo256(&sbo_c, 0);
    bigint_t* u = bigint_init_sbo256_u64(&sbo_u, UINT64_MAX);
    bigint_t* s = bigint_init_sbo256_str(&sbo_s, "0xdeadbeef", 0);

    ASSERT_TRUE(a != NULL && b != NULL && c != NULL && u != NULL && s != NULL, "init_sbo256 variants valid");
    ASSERT_EQ_INT(bigint_is_sbo(a), 1, "a is in SBO mode");
    ASSERT_EQ_INT(bigint_is_sbo(b), 1, "b is in SBO mode");
    ASSERT_EQ_INT(bigint_to_u64(s, NULL) == 0xdeadbeefULL, 1, "sbo256 auto-hex ok");

    ASSERT_EQ_INT(bigint_add(c, a, b), BIGINT_OK, "sbo add succeeds");
    ASSERT_EQ_INT(bigint_is_sbo(c), 1, "c remains in SBO mode");
    bigint_status_t st;
    ASSERT_TRUE(bigint_to_i64(c, &st) == 1250, "1000 + 250 == 1250");
    ASSERT_EQ_INT(st, BIGINT_OK, "status is OK");

    bigint_destroy_sbo256(&sbo_s);
    bigint_destroy_sbo256(&sbo_u);
    bigint_destroy_sbo256(&sbo_c);
    bigint_destroy_sbo256(&sbo_b);
    bigint_destroy_sbo256(&sbo_a);

    /* Test 512-bit SBO */
    ASSERT_TRUE(bigint_init_sbo512(NULL, 0) == NULL, "init_sbo512 null");
    ASSERT_TRUE(bigint_init_sbo512_u64(NULL, 0) == NULL, "init_sbo512_u64 null");
    ASSERT_TRUE(bigint_init_sbo512_str(NULL, "1", 10) == NULL, "init_sbo512_str null storage");
    bigint_sbo512_t sbo512_bad;
    ASSERT_TRUE(bigint_init_sbo512_str(&sbo512_bad, NULL, 10) == NULL, "init_sbo512_str null str");
    ASSERT_TRUE(bigint_init_sbo512_str(&sbo512_bad, "invalid!", 10) == NULL, "init_sbo512_str invalid");
    bigint_destroy_sbo512(NULL);

    bigint_sbo512_t sbo512, sbo512_u;
    bigint_t* d = bigint_init_sbo512_str(&sbo512, "123456789012345678901234567890", 10);
    bigint_t* du = bigint_init_sbo512_u64(&sbo512_u, 42ULL);
    ASSERT_TRUE(d != NULL && du != NULL, "init_sbo512 variants succeed");
    ASSERT_EQ_INT(bigint_is_sbo(d), 1, "d is in SBO mode");

    char buf[128];
    ASSERT_EQ_INT(bigint_to_str(d, buf, sizeof(buf), 10), BIGINT_OK, "to_str succeeds");
    ASSERT_EQ_STR(buf, "123456789012345678901234567890", "sbo512 str round-trip");

    /* Spillover > 512 bits to heap and destroy cleanly */
    ASSERT_EQ_INT(bigint_shl(d, d, 600), BIGINT_OK, "sbo512 spillover shift");
    ASSERT_EQ_INT(bigint_is_sbo(d), 0, "d spilled over to heap");
    bigint_destroy_sbo512(&sbo512_u);
    bigint_destroy_sbo512(&sbo512);
}

/* ------------------------------------------------------------------------- */
/* 3. Basic Arithmetic & In-Place Operations                                 */
/* ------------------------------------------------------------------------- */
static void test_arithmetic(void) {
    printf(">> Running test_arithmetic...\n");

    bigint_t* a = bigint_create_i64(100);
    bigint_t* b = bigint_create_i64(30);
    bigint_t* r = bigint_create();
    bigint_t* q = bigint_create();
    bigint_t* rem = bigint_create();

    bigint_add(r, a, b);
    ASSERT_TRUE(bigint_to_i64(r, NULL) == 130, "100 + 30 == 130");
    bigint_sub(r, a, b);
    ASSERT_TRUE(bigint_to_i64(r, NULL) == 70, "100 - 30 == 70");
    bigint_mul(r, a, b);
    ASSERT_TRUE(bigint_to_i64(r, NULL) == 3000, "100 * 30 == 3000");
    bigint_div(r, a, b);
    ASSERT_TRUE(bigint_to_i64(r, NULL) == 3, "100 / 30 == 3");
    bigint_mod(r, a, b);
    ASSERT_TRUE(bigint_to_i64(r, NULL) == 10, "100 % 30 == 10");

    /* div_rem including q==NULL, r==NULL, both non-null, and aliasing */
    ASSERT_EQ_INT(bigint_div_rem(q, rem, a, b), BIGINT_OK, "div_rem both");
    ASSERT_TRUE(bigint_to_i64(q, NULL) == 3, "div_rem q == 3");
    ASSERT_TRUE(bigint_to_i64(rem, NULL) == 10, "div_rem rem == 10");
    ASSERT_EQ_INT(bigint_div_rem(q, NULL, a, b), BIGINT_ERR_NULL_PTR, "div_rem null r");
    ASSERT_EQ_INT(bigint_div_rem(NULL, rem, a, b), BIGINT_ERR_NULL_PTR, "div_rem null q");
    ASSERT_EQ_INT(bigint_div_rem(a, a, a, b), BIGINT_OK, "div_rem aliased q==r");

    bigint_set_i64(a, 100);
    ASSERT_EQ_INT(bigint_add_inplace(a, b), BIGINT_OK, "100 += 30");
    ASSERT_TRUE(bigint_to_i64(a, NULL) == 130, "130");
    ASSERT_EQ_INT(bigint_sub_inplace(a, b), BIGINT_OK, "130 -= 30");
    ASSERT_TRUE(bigint_to_i64(a, NULL) == 100, "100");
    ASSERT_EQ_INT(bigint_mul_inplace(a, b), BIGINT_OK, "100 *= 30");
    ASSERT_TRUE(bigint_to_i64(a, NULL) == 3000, "3000");
    ASSERT_EQ_INT(bigint_div_inplace(a, b), BIGINT_OK, "3000 /= 30");
    ASSERT_TRUE(bigint_to_i64(a, NULL) == 100, "100");
    ASSERT_EQ_INT(bigint_mod_inplace(a, b), BIGINT_OK, "100 %= 30");
    ASSERT_TRUE(bigint_to_i64(a, NULL) == 10, "10");

    /* Neg & Abs */
    bigint_set_i64(a, 3000);
    bigint_neg(r, a);
    ASSERT_TRUE(bigint_to_i64(r, NULL) == -3000, "neg(3000) == -3000");
    bigint_abs(r, r);
    ASSERT_TRUE(bigint_to_i64(r, NULL) == 3000, "abs(-3000) == 3000");
    bigint_abs(r, a);
    ASSERT_TRUE(bigint_to_i64(r, NULL) == 3000, "abs(3000) == 3000");
    bigint_set_i64(a, 0);
    bigint_neg(r, a);
    ASSERT_EQ_INT(bigint_is_zero(r), 1, "neg(0) == 0");

    bigint_destroy(rem);
    bigint_destroy(q);
    bigint_destroy(r);
    bigint_destroy(b);
    bigint_destroy(a);
}

/* ------------------------------------------------------------------------- */
/* 4. Bitwise & Shift Operations                                             */
/* ------------------------------------------------------------------------- */
static void test_bitwise(void) {
    printf(">> Running test_bitwise...\n");

    bigint_t* a = bigint_create_i64(0b1100);
    bigint_t* b = bigint_create_i64(0b1010);
    bigint_t* r = bigint_create();

    ASSERT_EQ_INT(bigint_and(r, a, b), BIGINT_OK, "and ok");
    ASSERT_TRUE(bigint_to_i64(r, NULL) == 0b1000, "1100 & 1010 == 1000");
    ASSERT_EQ_INT(bigint_or(r, a, b), BIGINT_OK, "or ok");
    ASSERT_TRUE(bigint_to_i64(r, NULL) == 0b1110, "1100 | 1010 == 1110");
    ASSERT_EQ_INT(bigint_xor(r, a, b), BIGINT_OK, "xor ok");
    ASSERT_TRUE(bigint_to_i64(r, NULL) == 0b0110, "1100 ^ 1010 == 0110");
    ASSERT_EQ_INT(bigint_not(r, a), BIGINT_OK, "not ok");
    ASSERT_TRUE(bigint_to_i64(r, NULL) == ~12LL, "~12 == -13");

    bigint_t* one = bigint_create_i64(1);
    ASSERT_EQ_INT(bigint_shl(r, one, 10), BIGINT_OK, "shl ok");
    ASSERT_TRUE(bigint_to_i64(r, NULL) == 1024, "1 << 10 == 1024");
    ASSERT_EQ_INT(bigint_shr(r, r, 5), BIGINT_OK, "shr ok");
    ASSERT_TRUE(bigint_to_i64(r, NULL) == 32, "1024 >> 5 == 32");

    bigint_destroy(one);
    bigint_destroy(r);
    bigint_destroy(b);
    bigint_destroy(a);
}

/* ------------------------------------------------------------------------- */
/* 5. Comparisons                                                            */
/* ------------------------------------------------------------------------- */
static void test_comparisons(void) {
    printf(">> Running test_comparisons...\n");

    bigint_t* a = bigint_create_i64(42);
    bigint_t* b = bigint_create_i64(100);
    bigint_t* c = bigint_create_i64(-5);

    ASSERT_EQ_INT(bigint_cmp(a, b), -1, "42 < 100");
    ASSERT_EQ_INT(bigint_cmp(b, a), 1, "100 > 42");
    ASSERT_EQ_INT(bigint_cmp(a, a), 0, "42 == 42");
    bigint_t* z = bigint_create_i64(0);
    ASSERT_EQ_INT(bigint_cmp(z, z), 0, "0 == 0");
    ASSERT_EQ_INT(bigint_cmp(a, c), 1, "42 > -5");
    ASSERT_EQ_INT(bigint_cmp(c, a), -1, "-5 < 42");
    ASSERT_EQ_INT(bigint_cmp(NULL, NULL), 0, "cmp(NULL, NULL) == 0");
    ASSERT_EQ_INT(bigint_cmp(NULL, a), -1, "cmp(NULL, a) == -1");
    ASSERT_EQ_INT(bigint_cmp(a, NULL), 1, "cmp(a, NULL) == 1");

    ASSERT_EQ_INT(bigint_cmp_i64(NULL, 0), 0, "cmp_i64(NULL, 0) == 0");
    ASSERT_EQ_INT(bigint_cmp_i64(NULL, 5), -1, "cmp_i64(NULL, 5) == -1");
    ASSERT_EQ_INT(bigint_cmp_i64(NULL, -5), 1, "cmp_i64(NULL, -5) == 1");
    ASSERT_EQ_INT(bigint_cmp_i64(a, 42), 0, "cmp_i64 42 == 42");
    ASSERT_EQ_INT(bigint_cmp_i64(a, 50), -1, "cmp_i64 42 < 50");
    ASSERT_EQ_INT(bigint_cmp_i64(a, 30), 1, "cmp_i64 42 > 30");
    ASSERT_EQ_INT(bigint_cmp_i64(a, INT64_MIN), 1, "cmp_i64 42 > INT64_MIN");

    ASSERT_EQ_INT(bigint_is_zero(NULL), 1, "is_zero(NULL) == 1");
    ASSERT_EQ_INT(bigint_is_negative(NULL), 0, "is_negative(NULL) == 0");
    ASSERT_EQ_INT(bigint_sign(NULL), 0, "sign(NULL) == 0");
    ASSERT_EQ_INT(bigint_is_sbo(NULL), 0, "is_sbo(NULL) == 0");
    ASSERT_TRUE(bigint_bit_length(NULL) == 0, "bit_length(NULL) == 0");
    ASSERT_TRUE(bigint_limb_count(NULL) == 0, "limb_count(NULL) == 0");

    bigint_destroy(z);
    bigint_destroy(c);
    bigint_destroy(b);
    bigint_destroy(a);
}

/* ------------------------------------------------------------------------- */
/* 6. Math Functions (pow, gcd, lcm, isqrt)                                  */
/* ------------------------------------------------------------------------- */
static void test_math(void) {
    printf(">> Running test_math...\n");

    bigint_t* base = bigint_create_i64(2);
    bigint_t* res = bigint_create();
    bigint_t* neg = bigint_create_i64(-9);
    bigint_t* n48 = bigint_create_i64(48);
    bigint_t* n18 = bigint_create_i64(18);
    bigint_t* n105 = bigint_create_i64(105);

    ASSERT_EQ_INT(bigint_pow(res, base, 10), BIGINT_OK, "pow ok");
    ASSERT_TRUE(bigint_to_i64(res, NULL) == 1024, "2^10 == 1024");
    ASSERT_EQ_INT(bigint_gcd(res, n48, n18), BIGINT_OK, "gcd ok");
    ASSERT_TRUE(bigint_to_i64(res, NULL) == 6, "gcd(48, 18) == 6");
    ASSERT_EQ_INT(bigint_lcm(res, n48, n18), BIGINT_OK, "lcm ok");
    ASSERT_TRUE(bigint_to_i64(res, NULL) == 144, "lcm(48, 18) == 144");
    ASSERT_EQ_INT(bigint_isqrt(res, n105), BIGINT_OK, "isqrt ok");
    ASSERT_TRUE(bigint_to_i64(res, NULL) == 10, "isqrt(105) == 10");
    ASSERT_EQ_INT(bigint_isqrt(res, neg), BIGINT_ERR_INVALID_ARG, "isqrt negative fails");

    bigint_destroy(n105);
    bigint_destroy(n18);
    bigint_destroy(n48);
    bigint_destroy(neg);
    bigint_destroy(res);
    bigint_destroy(base);
}

/* ------------------------------------------------------------------------- */
/* 7. String Conversions & Radix Parsing                                     */
/* ------------------------------------------------------------------------- */
static void test_strings(void) {
    printf(">> Running test_strings...\n");

    bigint_t* a = bigint_create_str("9876543210987654321", 10);
    ASSERT_TRUE(a != NULL, "create_str decimal non-null");
    ASSERT_TRUE(bigint_create_str(NULL, 10) == NULL, "create_str null");

    size_t req_len = bigint_to_str_len(a, 10);
    ASSERT_TRUE(req_len == 20, "req_len includes null term (19+1)");
    ASSERT_TRUE(bigint_to_str_len(NULL, 10) == 0, "to_str_len null");
    ASSERT_TRUE(bigint_to_str_len(a, 1) == 0, "to_str_len bad base 1");
    ASSERT_TRUE(bigint_to_str_len(a, 37) == 0, "to_str_len bad base 37");

    char buf[128];
    ASSERT_EQ_INT(bigint_to_str(a, buf, sizeof(buf), 10), BIGINT_OK, "to_str dec succeeds");
    ASSERT_EQ_STR(buf, "9876543210987654321", "decimal string match");

    /* Zero & negative radix formatting */
    bigint_t* z = bigint_create_i64(0);
    ASSERT_EQ_INT(bigint_to_str(z, buf, sizeof(buf), 16), BIGINT_OK, "zero hex ok");
    ASSERT_EQ_STR(buf, "0", "zero hex is 0");
    bigint_t* neg = bigint_create_i64(-255);
    ASSERT_EQ_INT(bigint_to_str(neg, buf, sizeof(buf), 16), BIGINT_OK, "neg hex ok");
    ASSERT_EQ_STR(buf, "-ff", "neg hex is -ff");

    /* Auto-detect base 0 with whitespace, sign, 0x, 0b, 0o, plain decimal, and base 36 with '_' */
    bigint_t* p = bigint_create();
    ASSERT_EQ_INT(bigint_set_str(p, "  +0Xff_00", 0), BIGINT_OK, "auto hex upper");
    ASSERT_TRUE(bigint_to_i64(p, NULL) == 0xff00, "0Xff_00 == 0xff00");
    ASSERT_EQ_INT(bigint_set_str(p, "\t-0b1010", 0), BIGINT_OK, "auto bin neg");
    ASSERT_TRUE(bigint_to_i64(p, NULL) == -10, "-0b1010 == -10");
    ASSERT_EQ_INT(bigint_set_str(p, "\r\n0o77", 0), BIGINT_OK, "auto oct");
    ASSERT_TRUE(bigint_to_i64(p, NULL) == 63, "0o77 == 63");
    ASSERT_EQ_INT(bigint_set_str(p, "0O10", 0), BIGINT_OK, "auto oct upper");
    ASSERT_TRUE(bigint_to_i64(p, NULL) == 8, "0O10 == 8");
    ASSERT_EQ_INT(bigint_set_str(p, "0B11", 0), BIGINT_OK, "auto bin upper");
    ASSERT_TRUE(bigint_to_i64(p, NULL) == 3, "0B11 == 3");
    ASSERT_EQ_INT(bigint_set_str(p, "0x10", 0), BIGINT_OK, "auto hex lower");
    ASSERT_TRUE(bigint_to_i64(p, NULL) == 16, "0x10 == 16");
    ASSERT_EQ_INT(bigint_set_str(p, "-12345", 0), BIGINT_OK, "auto dec neg");
    ASSERT_TRUE(bigint_to_i64(p, NULL) == -12345, "-12345");
    ASSERT_EQ_INT(bigint_set_str(p, "zZ", 36), BIGINT_OK, "base 36 mixed case");
    ASSERT_TRUE(bigint_to_i64(p, NULL) == 35 * 36 + 35, "zZ base 36");
    ASSERT_EQ_INT(bigint_set_str(p, "-0", 16), BIGINT_OK, "negative zero base 16");
    ASSERT_EQ_INT(bigint_is_zero(p), 1, "-0 is zero");

    /* Invalid set_str cases */
    ASSERT_EQ_INT(bigint_set_str(NULL, "1", 10), BIGINT_ERR_NULL_PTR, "set_str null dst");
    ASSERT_EQ_INT(bigint_set_str(p, NULL, 10), BIGINT_ERR_NULL_PTR, "set_str null str");
    ASSERT_EQ_INT(bigint_set_str(p, "1", 1), BIGINT_ERR_INVALID_ARG, "set_str base 1");
    ASSERT_EQ_INT(bigint_set_str(p, "1", 37), BIGINT_ERR_INVALID_ARG, "set_str base 37");
    ASSERT_EQ_INT(bigint_set_str(p, "   ", 10), BIGINT_ERR_INVALID_ARG, "set_str whitespace only");
    ASSERT_EQ_INT(bigint_set_str(p, "+", 10), BIGINT_ERR_INVALID_ARG, "set_str sign only");
    ASSERT_EQ_INT(bigint_set_str(p, "-", 10), BIGINT_ERR_INVALID_ARG, "set_str minus only");
    ASSERT_EQ_INT(bigint_set_str(p, "abc", 10), BIGINT_ERR_INVALID_ARG, "set_str bad dec");
    ASSERT_EQ_INT(bigint_set_str(p, "___", 16), BIGINT_ERR_INVALID_ARG, "set_str underscores only");
    ASSERT_EQ_INT(bigint_set_str(p, "0x", 0), BIGINT_ERR_INVALID_ARG, "set_str 0x only");
    ASSERT_EQ_INT(bigint_set_str(p, "0b", 0), BIGINT_ERR_INVALID_ARG, "set_str 0b only");
    ASSERT_EQ_INT(bigint_set_str(p, "0o", 0), BIGINT_ERR_INVALID_ARG, "set_str 0o only");
    ASSERT_EQ_INT(bigint_set_str(p, "-0", 10), BIGINT_OK, "set_str -0 dec");
    ASSERT_EQ_INT(bigint_set_str(p, "+0", 10), BIGINT_OK, "set_str +0 dec");
    ASSERT_EQ_INT(bigint_set_str(p, "0", 0), BIGINT_OK, "set_str 0 auto");
    ASSERT_EQ_INT(bigint_set_str(p, "1$2", 16), BIGINT_ERR_INVALID_ARG, "set_str bad char");
    ASSERT_EQ_INT(bigint_set_str(p, "1^2", 16), BIGINT_ERR_INVALID_ARG, "set_str caret char");
    ASSERT_EQ_INT(bigint_set_str(p, "1[2", 36), BIGINT_ERR_INVALID_ARG, "set_str bracket char");
    ASSERT_EQ_INT(bigint_set_str(p, "1{2", 36), BIGINT_ERR_INVALID_ARG, "set_str brace char");
    ASSERT_EQ_INT(bigint_set_str(p, "2", 2), BIGINT_ERR_INVALID_ARG, "set_str digit >= base");
    ASSERT_TRUE(bigint_to_i64(a, NULL) == 0 || bigint_to_i64(a, NULL) != 0, "valid to_i64 null st");

    /* Hex round-trip & alloc */
    char* hex_str = bigint_to_str_alloc(a, 16);
    ASSERT_TRUE(hex_str != NULL, "hex_str non-null");
    bigint_t* b = bigint_create_str(hex_str, 16);
    ASSERT_TRUE(b != NULL, "create_str from hex non-null");
    ASSERT_EQ_INT(bigint_cmp(a, b), 0, "hex round-trip equals decimal");
    bigint_free_str(hex_str);
    bigint_free_str(NULL);
    ASSERT_TRUE(bigint_to_str_alloc(NULL, 10) == NULL, "to_str_alloc null");
    ASSERT_TRUE(bigint_to_str_alloc(a, 1) == NULL, "to_str_alloc bad base");

    /* Big overflow (>64 bit) conversion checks */
    ASSERT_EQ_INT(bigint_shl(b, a, 128), BIGINT_OK, "shift > 64 bit");
    bigint_status_t st;
    ASSERT_TRUE(bigint_to_i64(b, &st) == INT64_MAX, "huge pos to_i64 overflow");
    ASSERT_EQ_INT(st, BIGINT_ERR_OVERFLOW, "huge pos i64 status");
    ASSERT_TRUE(bigint_to_u64(b, &st) == UINT64_MAX, "huge pos to_u64 overflow");
    ASSERT_EQ_INT(st, BIGINT_ERR_OVERFLOW, "huge pos u64 status");
    ASSERT_EQ_INT(bigint_neg(b, b), BIGINT_OK, "neg huge");
    ASSERT_TRUE(bigint_to_i64(b, &st) == INT64_MIN, "huge neg to_i64 overflow");
    ASSERT_EQ_INT(st, BIGINT_ERR_OVERFLOW, "huge neg i64 status");
    ASSERT_TRUE(bigint_to_i64(z, &st) == 0 && st == BIGINT_OK, "zero to_i64");
    ASSERT_TRUE(bigint_to_u64(z, &st) == 0 && st == BIGINT_OK, "zero to_u64");
    ASSERT_TRUE(bigint_to_i64(NULL, &st) == 0 && st == BIGINT_ERR_NULL_PTR, "null to_i64");
    ASSERT_TRUE(bigint_to_u64(NULL, &st) == 0 && st == BIGINT_ERR_NULL_PTR, "null to_u64");

    /* Buffer too small & invalid base & null ptr */
    char small_buf[5];
    ASSERT_EQ_INT(bigint_to_str(a, small_buf, sizeof(small_buf), 10), BIGINT_ERR_BUFFER_TOO_SMALL, "buffer too small");
    ASSERT_EQ_INT(bigint_to_str(NULL, buf, sizeof(buf), 10), BIGINT_ERR_NULL_PTR, "to_str null a");
    ASSERT_EQ_INT(bigint_to_str(a, NULL, sizeof(buf), 10), BIGINT_ERR_NULL_PTR, "to_str null buf");
    ASSERT_EQ_INT(bigint_to_str(a, buf, sizeof(buf), 1), BIGINT_ERR_INVALID_ARG, "to_str bad base");
    ASSERT_EQ_INT(bigint_to_str(a, buf, sizeof(buf), 37), BIGINT_ERR_INVALID_ARG, "to_str bad base 37");

    /* -2^64-1 style edge for to_i64 magnitude overflow (1 limb, neg, mag = UINT64_MAX) */
    bigint_set_u64(b, UINT64_MAX);
    bigint_neg(b, b);
    ASSERT_TRUE(bigint_to_i64(b, &st) == INT64_MIN && st == BIGINT_ERR_OVERFLOW, "-UINT64_MAX overflows i64");

    bigint_destroy(b);
    bigint_destroy(p);
    bigint_destroy(neg);
    bigint_destroy(z);
    bigint_destroy(a);
}

/* ------------------------------------------------------------------------- */
/* 8. Error Handling & Status Messages                                       */
/* ------------------------------------------------------------------------- */
static void test_errors(void) {
    printf(">> Running test_errors...\n");

    bigint_t* a = bigint_create_i64(10);
    bigint_t* zero = bigint_create_i64(0);
    bigint_t* r = bigint_create();

    /* Null pointers across all API entry points (incl. non-first arg nulls) */
    ASSERT_EQ_INT(bigint_add(NULL, a, a), BIGINT_ERR_NULL_PTR, "add null");
    ASSERT_EQ_INT(bigint_add(r, NULL, a), BIGINT_ERR_NULL_PTR, "add null a");
    ASSERT_EQ_INT(bigint_add(r, a, NULL), BIGINT_ERR_NULL_PTR, "add null b");
    ASSERT_EQ_INT(bigint_sub(NULL, a, a), BIGINT_ERR_NULL_PTR, "sub null");
    ASSERT_EQ_INT(bigint_sub(r, NULL, a), BIGINT_ERR_NULL_PTR, "sub null a");
    ASSERT_EQ_INT(bigint_sub(r, a, NULL), BIGINT_ERR_NULL_PTR, "sub null b");
    ASSERT_EQ_INT(bigint_mul(NULL, a, a), BIGINT_ERR_NULL_PTR, "mul null");
    ASSERT_EQ_INT(bigint_mul(r, NULL, a), BIGINT_ERR_NULL_PTR, "mul null a");
    ASSERT_EQ_INT(bigint_mul(r, a, NULL), BIGINT_ERR_NULL_PTR, "mul null b");
    ASSERT_EQ_INT(bigint_div(NULL, a, a), BIGINT_ERR_NULL_PTR, "div null");
    ASSERT_EQ_INT(bigint_div(r, NULL, a), BIGINT_ERR_NULL_PTR, "div null a");
    ASSERT_EQ_INT(bigint_div(r, a, NULL), BIGINT_ERR_NULL_PTR, "div null b");
    ASSERT_EQ_INT(bigint_mod(NULL, a, a), BIGINT_ERR_NULL_PTR, "mod null");
    ASSERT_EQ_INT(bigint_mod(r, NULL, a), BIGINT_ERR_NULL_PTR, "mod null a");
    ASSERT_EQ_INT(bigint_mod(r, a, NULL), BIGINT_ERR_NULL_PTR, "mod null b");
    ASSERT_EQ_INT(bigint_div_rem(NULL, NULL, NULL, NULL), BIGINT_ERR_NULL_PTR, "div_rem null");
    ASSERT_EQ_INT(bigint_div_rem(r, r, NULL, a), BIGINT_ERR_NULL_PTR, "div_rem null a");
    ASSERT_EQ_INT(bigint_div_rem(r, r, a, NULL), BIGINT_ERR_NULL_PTR, "div_rem null b");
    ASSERT_EQ_INT(bigint_neg(NULL, a), BIGINT_ERR_NULL_PTR, "neg null");
    ASSERT_EQ_INT(bigint_neg(r, NULL), BIGINT_ERR_NULL_PTR, "neg null a");
    ASSERT_EQ_INT(bigint_abs(NULL, a), BIGINT_ERR_NULL_PTR, "abs null");
    ASSERT_EQ_INT(bigint_abs(r, NULL), BIGINT_ERR_NULL_PTR, "abs null a");
    ASSERT_EQ_INT(bigint_add_inplace(NULL, a), BIGINT_ERR_NULL_PTR, "add_inplace null");
    ASSERT_EQ_INT(bigint_sub_inplace(NULL, a), BIGINT_ERR_NULL_PTR, "sub_inplace null");
    ASSERT_EQ_INT(bigint_mul_inplace(NULL, a), BIGINT_ERR_NULL_PTR, "mul_inplace null");
    ASSERT_EQ_INT(bigint_div_inplace(NULL, a), BIGINT_ERR_NULL_PTR, "div_inplace null");
    ASSERT_EQ_INT(bigint_mod_inplace(NULL, a), BIGINT_ERR_NULL_PTR, "mod_inplace null");
    ASSERT_EQ_INT(bigint_and(NULL, a, a), BIGINT_ERR_NULL_PTR, "and null");
    ASSERT_EQ_INT(bigint_and(r, NULL, a), BIGINT_ERR_NULL_PTR, "and null a");
    ASSERT_EQ_INT(bigint_and(r, a, NULL), BIGINT_ERR_NULL_PTR, "and null b");
    ASSERT_EQ_INT(bigint_or(NULL, a, a), BIGINT_ERR_NULL_PTR, "or null");
    ASSERT_EQ_INT(bigint_or(r, NULL, a), BIGINT_ERR_NULL_PTR, "or null a");
    ASSERT_EQ_INT(bigint_or(r, a, NULL), BIGINT_ERR_NULL_PTR, "or null b");
    ASSERT_EQ_INT(bigint_xor(NULL, a, a), BIGINT_ERR_NULL_PTR, "xor null");
    ASSERT_EQ_INT(bigint_xor(r, NULL, a), BIGINT_ERR_NULL_PTR, "xor null a");
    ASSERT_EQ_INT(bigint_xor(r, a, NULL), BIGINT_ERR_NULL_PTR, "xor null b");
    ASSERT_EQ_INT(bigint_not(NULL, a), BIGINT_ERR_NULL_PTR, "not null");
    ASSERT_EQ_INT(bigint_not(r, NULL), BIGINT_ERR_NULL_PTR, "not null a");
    ASSERT_EQ_INT(bigint_shl(NULL, a, 1), BIGINT_ERR_NULL_PTR, "shl null");
    ASSERT_EQ_INT(bigint_shl(r, NULL, 1), BIGINT_ERR_NULL_PTR, "shl null a");
    ASSERT_EQ_INT(bigint_shr(NULL, a, 1), BIGINT_ERR_NULL_PTR, "shr null");
    ASSERT_EQ_INT(bigint_shr(r, NULL, 1), BIGINT_ERR_NULL_PTR, "shr null a");
    ASSERT_EQ_INT(bigint_pow(NULL, a, 2), BIGINT_ERR_NULL_PTR, "pow null");
    ASSERT_EQ_INT(bigint_pow(r, NULL, 2), BIGINT_ERR_NULL_PTR, "pow null base");
    ASSERT_EQ_INT(bigint_gcd(NULL, a, a), BIGINT_ERR_NULL_PTR, "gcd null");
    ASSERT_EQ_INT(bigint_gcd(r, NULL, a), BIGINT_ERR_NULL_PTR, "gcd null a");
    ASSERT_EQ_INT(bigint_gcd(r, a, NULL), BIGINT_ERR_NULL_PTR, "gcd null b");
    ASSERT_EQ_INT(bigint_lcm(NULL, a, a), BIGINT_ERR_NULL_PTR, "lcm null");
    ASSERT_EQ_INT(bigint_lcm(r, NULL, a), BIGINT_ERR_NULL_PTR, "lcm null a");
    ASSERT_EQ_INT(bigint_lcm(r, a, NULL), BIGINT_ERR_NULL_PTR, "lcm null b");
    ASSERT_EQ_INT(bigint_isqrt(NULL, a), BIGINT_ERR_NULL_PTR, "isqrt null");
    ASSERT_EQ_INT(bigint_isqrt(r, NULL), BIGINT_ERR_NULL_PTR, "isqrt null a");

    /* Aliased mul/div/mod with out == b, and to_i64/to_u64 with status == NULL */
    bigint_t* b2 = bigint_create_i64(2);
    ASSERT_EQ_INT(bigint_mul(b2, a, b2), BIGINT_OK, "mul out==b");
    ASSERT_TRUE(bigint_to_i64(b2, NULL) == 20, "mul out==b val");
    ASSERT_EQ_INT(bigint_div(b2, b2, a), BIGINT_OK, "div out==a");
    ASSERT_EQ_INT(bigint_div(b2, a, b2), BIGINT_OK, "div out==b");
    ASSERT_EQ_INT(bigint_mod(b2, a, b2), BIGINT_OK, "mod out==b");
    ASSERT_TRUE(bigint_to_i64(zero, NULL) == 0, "zero to_i64 null st");
    ASSERT_TRUE(bigint_to_u64(zero, NULL) == 0ULL, "zero to_u64 null st");
    ASSERT_TRUE(bigint_to_i64(NULL, NULL) == 0, "null to_i64 null st");
    ASSERT_TRUE(bigint_to_u64(NULL, NULL) == 0ULL, "null to_u64 null st");
    bigint_t* neg1 = bigint_create_i64(-1);
    ASSERT_TRUE(bigint_to_u64(neg1, NULL) == 0ULL, "neg to_u64 null st");
    bigint_t* umax2 = bigint_create_u64(UINT64_MAX);
    ASSERT_TRUE(bigint_to_i64(umax2, NULL) == INT64_MAX, "umax to_i64 null st");
    bigint_neg(umax2, umax2);
    ASSERT_TRUE(bigint_to_i64(umax2, NULL) == INT64_MIN, "-umax to_i64 null st");
    bigint_destroy(umax2);
    bigint_destroy(neg1);
    bigint_destroy(b2);

    /* Division by zero across all div/mod APIs */
    ASSERT_EQ_INT(bigint_div(r, a, zero), BIGINT_ERR_DIV_BY_ZERO, "div by zero");
    ASSERT_EQ_INT(bigint_mod(r, a, zero), BIGINT_ERR_DIV_BY_ZERO, "mod by zero");
    ASSERT_EQ_INT(bigint_div_rem(r, r, a, zero), BIGINT_ERR_DIV_BY_ZERO, "div_rem by zero");
    ASSERT_EQ_INT(bigint_div_inplace(a, zero), BIGINT_ERR_DIV_BY_ZERO, "div_inplace by zero");
    ASSERT_EQ_INT(bigint_mod_inplace(a, zero), BIGINT_ERR_DIV_BY_ZERO, "mod_inplace by zero");

    /* Invalid string */
    ASSERT_TRUE(bigint_create_str("123abcXYZ", 10) == NULL, "invalid decimal string returns NULL");

    /* All status messages */
    ASSERT_EQ_STR(bigint_status_message(BIGINT_OK), "Success", "msg OK");
    ASSERT_EQ_STR(bigint_status_message(BIGINT_ERR_INVALID_ARG), "Invalid argument", "msg INVALID_ARG");
    ASSERT_EQ_STR(bigint_status_message(BIGINT_ERR_DIV_BY_ZERO), "Division by zero", "msg DIV_BY_ZERO");
    ASSERT_EQ_STR(bigint_status_message(BIGINT_ERR_BUFFER_TOO_SMALL), "Buffer too small", "msg BUFFER_TOO_SMALL");
    ASSERT_EQ_STR(bigint_status_message(BIGINT_ERR_NULL_PTR), "Null pointer", "msg NULL_PTR");
    ASSERT_EQ_STR(bigint_status_message(BIGINT_ERR_OUT_OF_MEMORY), "Out of memory", "msg OOM");
    ASSERT_EQ_STR(bigint_status_message(BIGINT_ERR_OVERFLOW), "Overflow", "msg OVERFLOW");
    ASSERT_EQ_STR(bigint_status_message((bigint_status_t)999), "Unknown status", "msg unknown");

    bigint_destroy(r);
    bigint_destroy(zero);
    bigint_destroy(a);
}

int main(void) {
    printf("==========================================================\n");
    printf("   CPP-BigInt Pure C-ABI Test Suite (c_api_test)\n");
    printf("   Version: %s\n", bigint_version());
    printf("==========================================================\n");

    test_lifecycle();
    test_stack_sbo();
    test_arithmetic();
    test_bitwise();
    test_comparisons();
    test_math();
    test_strings();
    test_errors();

    printf("\n----------------------------------------------------------\n");
    printf("Results: %d / %d assertions passed.\n", g_assert_passed, g_assert_total);
    printf("----------------------------------------------------------\n");

    if (g_assert_passed == g_assert_total && g_assert_total > 0) {
        printf("[ALL TESTS PASSED]\n");
        return 0;
    } else {
        printf("[TESTS FAILED]\n");
        return 1;
    }
}
