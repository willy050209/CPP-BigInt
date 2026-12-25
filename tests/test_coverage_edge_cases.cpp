// filepath: tests/test_coverage_edge_cases.cpp
/**
 * @file test_coverage_edge_cases.cpp
 * @brief Targeted unit tests exercising edge cases across all headers for >95% line/branch coverage.
 */

#include "test_helpers.hpp"
#include <numeric/BigInt.hpp>
#include <numeric/BigIntMath.hpp>
#include <numeric/Bitset.hpp>
#include <array>
#include <bitset>
#include <cstdint>
#include <format>
#include <iostream>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {

using numeric::BasicBigInt;
using numeric::BigInt;
using numeric::BigIntBase;
using numeric::BigIntError;
using numeric::bigint;
using numeric::detail::BigIntCore;
using numeric::detail::BigIntIntrinsics;

template <typename Fn>
auto expect_throws(Fn&& fn, const std::string_view label) -> void {
    bool caught{false};
    try {
        fn();
    } catch (const std::exception&) {
        caught = true;
    }
    if (!caught) {
        std::cerr << "[FAIL] Expected exception for: " << label << "\n";
    }
    TEST_ASSERT(caught);
}

auto make_pattern_bigint(const std::size_t limbs, const std::uint64_t seed) -> bigint {
    bigint x;
    x.resize(limbs, 0ULL);
    auto sp{x.as_span()};
    std::uint64_t state{seed};
    for (std::size_t i{0}; i < limbs; ++i) {
        state = state * 6364136223846793005ULL + 1442695040888963407ULL;
        sp[i] = state;
    }
    if (limbs > 0U && sp[limbs - 1U] == 0ULL) {
        sp[limbs - 1U] = 1ULL;
    }
    x.m_sign = (limbs > 0U) ? 1 : 0;
    x.normalize();
    return x;
}

auto test_intrinsics_edges() -> void {
    std::uint64_t out{0};
    TEST_ASSERT(BigIntIntrinsics::adc64(1, 0xFFFFFFFFFFFFFFFFULL, 0ULL, out) == 1U && out == 0ULL);
    TEST_ASSERT(BigIntIntrinsics::sbb64(1, 0ULL, 0ULL, out) == 1U && out == 0xFFFFFFFFFFFFFFFFULL);
    TEST_ASSERT(BigIntIntrinsics::clz64(0ULL) == 64);
    TEST_ASSERT(BigIntIntrinsics::clz64(1ULL) == 63);
    TEST_ASSERT(BigIntIntrinsics::clz64(0x8000000000000000ULL) == 0);

    std::uint64_t hi{0};
    const std::uint64_t lo{BigIntIntrinsics::mul64_wide(0xFFFFFFFFFFFFFFFFULL, 0xFFFFFFFFFFFFFFFFULL, hi)};
    TEST_ASSERT(hi == 0xFFFFFFFFFFFFFFFEULL && lo == 1ULL);

    // div128_64: hi == 0 fast path + high-bit divisor + Knuth adjustment loops on AArch64
    std::uint64_t rem{0};
    TEST_ASSERT(BigIntIntrinsics::div128_64(0ULL, 100ULL, 7ULL, rem) == 14ULL && rem == 2ULL);
    TEST_ASSERT(BigIntIntrinsics::div128_64(1ULL, 0ULL, 0x8000000000000001ULL, rem) == 1ULL);
    TEST_ASSERT(rem == 0x7FFFFFFFFFFFFFFFULL);
    TEST_ASSERT(BigIntIntrinsics::div128_64(0xFFFFFFFFFFFFFFFEULL, 0xFFFFFFFFFFFFFFFFULL,
                                            0xFFFFFFFFFFFFFFFFULL, rem) == 0xFFFFFFFFFFFFFFFFULL);
    TEST_ASSERT(rem == 0xFFFFFFFFFFFFFFFEULL);

    // div_recip_radix10_19 exact boundary where initial estimate may adjust
    constexpr std::uint64_t d19{10000000000000000000ULL};
    const std::uint64_t q1{BigIntIntrinsics::div_recip_radix10_19(0ULL, d19, rem)};
    TEST_ASSERT(q1 == 1ULL && rem == 0ULL);
    const std::uint64_t q2{BigIntIntrinsics::div_recip_radix10_19(d19 - 1ULL, 0xFFFFFFFFFFFFFFFFULL, rem)};
    std::uint64_t ref_rem{0};
    const std::uint64_t ref_q{BigIntIntrinsics::div128_64(d19 - 1ULL, 0xFFFFFFFFFFFFFFFFULL, d19, ref_rem)};
    TEST_ASSERT(q2 == ref_q && rem == ref_rem);
    const std::uint64_t q3{BigIntIntrinsics::div_recip_radix10_19(1ULL, 0ULL, rem)};
    const std::uint64_t ref_q3{BigIntIntrinsics::div128_64(1ULL, 0ULL, d19, ref_rem)};
    TEST_ASSERT(q3 == ref_q3 && rem == ref_rem);

    // shld64 / shrd64 with shift == 0, 1, 63
    TEST_ASSERT(BigIntIntrinsics::shld64(0x1234ULL, 0xABCDULL, 0U) == 0x1234ULL);
    TEST_ASSERT(BigIntIntrinsics::shld64(0x1ULL, 0x8000000000000000ULL, 1U) == 0x3ULL);
    TEST_ASSERT(BigIntIntrinsics::shld64(0x1ULL, 0xAAAAAAAAAAAAAAAAULL, 63U) == 0xD555555555555555ULL);
    TEST_ASSERT(BigIntIntrinsics::shrd64(0x1234ULL, 0xABCDULL, 0U) == 0xABCDULL);
    TEST_ASSERT(BigIntIntrinsics::shrd64(0x1ULL, 0x2ULL, 1U) == 0x8000000000000001ULL);
    TEST_ASSERT(BigIntIntrinsics::shrd64(0x5ULL, 0x8000000000000000ULL, 63U) == 0xBULL);

    // mul_1_raw, addmul_1_raw, submul_1_raw
    std::array<std::uint64_t, 3> src{0xFFFFFFFFFFFFFFFFULL, 0xFFFFFFFFFFFFFFFFULL, 1ULL};
    std::array<std::uint64_t, 3> dst{};
    TEST_ASSERT(BigIntIntrinsics::mul_1_raw(dst, src, 2ULL) == 0ULL);
    TEST_ASSERT(dst[0] == 0xFFFFFFFFFFFFFFFEULL && dst[1] == 0xFFFFFFFFFFFFFFFFULL && dst[2] == 3ULL);
    const std::uint64_t am_c{BigIntIntrinsics::addmul_1_raw(dst, src, 0xFFFFFFFFFFFFFFFFULL)};
    TEST_ASSERT(am_c == 2ULL);
    TEST_ASSERT(BigIntIntrinsics::submul_1_raw(dst, src, 0xFFFFFFFFFFFFFFFFULL) == 2ULL);
    std::array<std::uint64_t, 1> d1{0ULL};
    std::array<std::uint64_t, 1> s1{5ULL};
    TEST_ASSERT(BigIntIntrinsics::submul_1_raw(d1, s1, 1ULL) == 1ULL);
    TEST_ASSERT(BigIntIntrinsics::addmul_1_raw(std::span<std::uint64_t>{}, std::span<const std::uint64_t>{}, 3ULL) == 0ULL);
    TEST_ASSERT(BigIntIntrinsics::mul_1_raw(std::span<std::uint64_t>{}, std::span<const std::uint64_t>{}, 3ULL) == 0ULL);
    TEST_ASSERT(BigIntIntrinsics::submul_1_raw(std::span<std::uint64_t>{}, std::span<const std::uint64_t>{}, 3ULL) == 0ULL);
}

auto test_storage_edges() -> void {
    // SBO=0 heap-only BasicBigInt<0>
    BasicBigInt<0> h0;
    TEST_ASSERT(h0.is_zero() && !h0.is_sbo() && h0.sbo_capacity() == 0U);
    h0.set_uint64(42ULL, 1);
    TEST_ASSERT(!h0.is_inline() && !h0.is_small() && h0[0] == 42ULL);
    h0.set_uint64(0ULL, 0);
    TEST_ASSERT(h0.is_zero());

    BasicBigInt<0> h1;
    h1.set_uint64(99ULL, 1);
    BasicBigInt<0> h2{h1};
    TEST_ASSERT(h2 == h1);
    h2.reserve(10U);
    h2.reserve(4U); // no-op when <= capacity
    TEST_ASSERT(h2.capacity() >= 10U);
    h2.resize(6U, 0xAAULL);
    TEST_ASSERT(h2.size() == 6U && h2[5] == 0xAAULL);
    h2.clear();
    TEST_ASSERT(h2.is_zero());
    h2.shrink_to_fit();

    // Cross-SBO copy/move and self-copy/self-move
    BasicBigInt<8> wide{make_pattern_bigint(6, 11ULL)};
    BasicBigInt<2> narrow{wide};
    TEST_ASSERT(narrow == wide);
    BasicBigInt<2> narrow_self{narrow};
    narrow_self.assign_from(narrow_self);
    narrow_self.move_from(std::move(narrow_self));
    TEST_ASSERT(narrow_self == wide);

    // Move small heap -> larger SBO
    BasicBigInt<0> heap_small;
    heap_small.set_uint64(777ULL, 1);
    BasicBigInt<4> sbo_dst;
    sbo_dst = std::move(heap_small);
    TEST_ASSERT(sbo_dst == 777 && sbo_dst.is_sbo());

    // Move SBO -> SBO=0 (zero and non-zero)
    BasicBigInt<4> sbo_zero{0};
    BasicBigInt<0> h_from_zero{std::move(sbo_zero)};
    TEST_ASSERT(h_from_zero.is_zero());
    BasicBigInt<4> sbo_val{12345};
    BasicBigInt<0> h_from_val{std::move(sbo_val)};
    TEST_ASSERT(h_from_val == 12345);

    // Copy SBO -> heap-backed small -> SBO shrink in assign_from
    BasicBigInt<4> sbo_a{55};
    BasicBigInt<4> sbo_big{make_pattern_bigint(6, 22ULL)};
    sbo_big.assign_from(sbo_a);
    TEST_ASSERT(sbo_big == 55);
    BasicBigInt<4> sbo_neg;
    sbo_neg.assign_negated(sbo_a);
    TEST_ASSERT(sbo_neg == -55);
    sbo_neg.assign_negated(BasicBigInt<4>{0});
    TEST_ASSERT(sbo_neg.is_zero());
    BasicBigInt<0> h_big{make_pattern_bigint(8, 33ULL)};
    BasicBigInt<4> sbo_shrink;
    sbo_shrink.assign_from(BasicBigInt<4>{0});
    sbo_shrink.assign_from(h_big);
    TEST_ASSERT(sbo_shrink == h_big);
    TEST_ASSERT(sbo_shrink.limbs() == sbo_shrink.data());
    TEST_ASSERT(sbo_shrink.is_negative() == false);

    // Assign small into BasicBigInt<2> that was heap-allocated (src_size <= m_sbo_capacity branch)
    BigIntBase base_no_buf;
    base_no_buf.assign_from(BasicBigInt<4>{0});
    base_no_buf.assign_from(h_big);
    TEST_ASSERT(base_no_buf.size() == 8U);
    base_no_buf.reset_heap();

    // Direct assign_from hitting m_sbo_capacity > 0 && src_size <= m_sbo_capacity with m_capacity < src_size
    BasicBigInt<4> empty_src{0};
    BasicBigInt<4> small_src{9};
    BasicBigInt<4> dst_sbo;
    dst_sbo.m_capacity = 0; // force branch where m_capacity < src_size but m_sbo_capacity == 4
    dst_sbo.assign_from(small_src);
    TEST_ASSERT(dst_sbo == 9 && dst_sbo.is_sbo());
    dst_sbo.m_capacity = 0;
    dst_sbo.assign_from(empty_src);
    TEST_ASSERT(dst_sbo.is_zero());
    // Also test BigIntBase default (m_sbo_capacity == 0) moving from heap
    BigIntBase b_empty;
    BigIntBase b_src;
    b_src.assign_from(h_big);
    b_empty.move_from(std::move(b_src));
    TEST_ASSERT(b_empty.size() == 8U);
}

auto test_arithmetic_edges() -> void {
    // compare_unsigned for 1, 2, 4, 6 limbs (equal, less, greater at every limb position)
    for (const std::size_t len : {1U, 2U, 4U, 6U}) {
        std::vector<std::uint64_t> a(len, 10ULL);
        std::vector<std::uint64_t> b(len, 10ULL);
        TEST_ASSERT(BigIntCore::compare_unsigned(a, b) == 0);
        for (std::size_t i{0}; i < len; ++i) {
            a[i] = 11ULL;
            TEST_ASSERT(BigIntCore::compare_unsigned(a, b) == 1);
            a[i] = 9ULL;
            TEST_ASSERT(BigIntCore::compare_unsigned(a, b) == -1);
            a[i] = 10ULL;
        }
    }

    // add_unsigned_sbo4 / sub_unsigned_sbo4 for all result sizes 0..5 & heap->SBO shrink
    bigint z{0};
    bigint r{make_pattern_bigint(6, 1ULL)};
    BigIntCore::add_unsigned_sbo4(r, z, z);
    TEST_ASSERT(r.is_zero() && r.is_sbo());
    bigint a1{1};
    r.m_sign = 1;
    BigIntCore::add_unsigned_sbo4(r, a1, z);
    TEST_ASSERT(r == 1);
    bigint a2{bigint{1} << 64};
    BigIntCore::add_unsigned_sbo4(r, a2, a1);
    TEST_ASSERT(r.size() == 2U);
    bigint a3{bigint{1} << 128};
    BigIntCore::add_unsigned_sbo4(r, a3, a1);
    TEST_ASSERT(r.size() == 3U);
    bigint a4{(bigint{1} << 256) - 1};
    BigIntCore::add_unsigned_sbo4(r, a4, a1);
    TEST_ASSERT(r.size() == 5U);
    BigIntCore::add_unsigned_sbo4(r, a4, z);
    TEST_ASSERT(r.size() == 4U);
    BasicBigInt<2> r2;
    BigIntCore::add_unsigned_sbo4(r2, a4, z);
    TEST_ASSERT(r2.size() == 4U);

    bigint sub_r{make_pattern_bigint(6, 2ULL)};
    BigIntCore::sub_unsigned_sbo4(sub_r, a1, a1);
    TEST_ASSERT(sub_r.is_zero() && sub_r.is_sbo());
    BigIntCore::sub_unsigned_sbo4(sub_r, a4, z);
    TEST_ASSERT(sub_r.size() == 4U);
    BigIntCore::sub_unsigned_sbo4(sub_r, a3, a1);
    TEST_ASSERT(sub_r.size() == 2U);
    bigint a3_keep{a3 + a1};
    BigIntCore::sub_unsigned_sbo4(sub_r, a3_keep, z);
    TEST_ASSERT(sub_r.size() == 3U);
    BigIntCore::sub_unsigned_sbo4(sub_r, a2, z);
    TEST_ASSERT(sub_r.size() == 2U);
    BigIntCore::sub_unsigned_sbo4(sub_r, a1, z);
    TEST_ASSERT(sub_r.size() == 1U);
    BasicBigInt<2> sub_r2;
    BigIntCore::sub_unsigned_sbo4(sub_r2, a4, z);
    TEST_ASSERT(sub_r2.size() == 4U);

    // add_unsigned_general self-aliasing: <=128 and >128 limbs, &res==&a and &res==&b, with & without carry
    auto test_add_alias = [](const std::size_t short_len, const std::size_t long_len, const bool all_ff) {
        bigint s_orig, l_orig;
        s_orig.resize(short_len, all_ff ? 0xFFFFFFFFFFFFFFFFULL : 5ULL);
        l_orig.resize(long_len, all_ff ? 0xFFFFFFFFFFFFFFFFULL : 7ULL);
        s_orig.m_sign = 1;
        l_orig.m_sign = 1;
        bigint ref;
        BigIntCore::add_unsigned_general(ref, s_orig, l_orig);
        ref.m_sign = 1;

        bigint a{s_orig};
        BigIntCore::add_unsigned_general(a, a, l_orig);
        a.m_sign = 1;
        TEST_ASSERT(a == ref);

        bigint b{s_orig};
        BigIntCore::add_unsigned_general(b, l_orig, b);
        b.m_sign = 1;
        TEST_ASSERT(b == ref);
    };
    test_add_alias(6, 12, false);
    test_add_alias(6, 12, true);
    test_add_alias(140, 150, false);
    test_add_alias(140, 150, true);

    // sub_magnitude_core self-aliasing (&res==&b) for <=128 and >128 limbs + non-alias borrow/copy
    auto test_sub_alias = [](const std::size_t short_len, const std::size_t long_len, const bool with_borrow) {
        bigint l_orig, s_orig;
        l_orig.resize(long_len, with_borrow ? 0ULL : 10ULL);
        l_orig.as_span()[long_len - 1U] = 5ULL;
        s_orig.resize(short_len, with_borrow ? 0xFFFFFFFFFFFFFFFFULL : 3ULL);
        l_orig.m_sign = 1;
        s_orig.m_sign = 1;
        bigint ref;
        BigIntCore::sub_magnitude_core(ref, l_orig, s_orig);
        ref.m_sign = (ref.size() > 0U) ? 1 : 0;

        bigint b{s_orig};
        BigIntCore::sub_magnitude_core(b, l_orig, b);
        b.m_sign = (b.size() > 0U) ? 1 : 0;
        TEST_ASSERT(b == ref);
    };
    test_sub_alias(6, 12, false);
    test_sub_alias(6, 12, true);
    test_sub_alias(140, 150, false);
    test_sub_alias(140, 150, true);

    // sub_magnitude_core shrinking to 0
    bigint big_x{make_pattern_bigint(8, 99ULL)};
    bigint big_y{big_x};
    bigint diff;
    BigIntCore::sub_magnitude_core(diff, big_x, big_y);
    TEST_ASSERT(diff.is_zero());

    // add_signed / sub_signed mixed signs with >4 limbs (|a| < |b|, |a| > |b|, |a| == |b|)
    bigint p10{make_pattern_bigint(10, 100ULL)};
    bigint p6{make_pattern_bigint(6, 200ULL)};
    bigint n10{-p10};
    bigint n6{-p6};
    TEST_ASSERT((p6 + n10) == -(p10 - p6));
    TEST_ASSERT((n6 + p10) == (p10 - p6));
    TEST_ASSERT((p6 - p10) == -(p10 - p6));
    TEST_ASSERT((p10 - p6) + n10 == n6);
    TEST_ASSERT((z + p6) == p6 && (p6 + z) == p6);
    TEST_ASSERT((z - p6) == n6 && (p6 - z) == p6);
    TEST_ASSERT((p10 + n10).is_zero() && (p10 - p10).is_zero());
}

auto test_bitwise_edges() -> void {
    // shift_left_limbs: zero, self-alias, normal
    bigint z{0};
    bigint res;
    BigIntCore::shift_left_limbs(res, z, 3U);
    TEST_ASSERT(res.is_zero());
    bigint sl{123};
    BigIntCore::shift_left_limbs(sl, sl, 2U);
    TEST_ASSERT(sl == (bigint{123} << 128));

    // shift_left self-alias: sizes 1, 2, 4, 6; with & without overflow; limb_shift > 0 & bit_shift == 0 / > 0
    for (const std::size_t len : {1U, 2U, 4U, 6U}) {
        bigint orig{make_pattern_bigint(len, 50ULL + len)};
        orig.as_span()[len - 1U] |= (1ULL << 63U); // ensure overflow on shift >= 1
        for (const std::size_t sh : {0U, 1U, 64U, 65U, 128U}) {
            bigint ref;
            BigIntCore::shift_left(ref, orig, sh);
            bigint tmp{orig};
            tmp <<= sh;
            TEST_ASSERT(tmp == ref);
        }
        bigint no_ovf{make_pattern_bigint(len, 60ULL + len)};
        no_ovf.as_span()[len - 1U] &= ~(1ULL << 63U);
        no_ovf.as_span()[len - 1U] |= 1ULL;
        bigint ref2;
        BigIntCore::shift_left(ref2, no_ovf, 1U);
        bigint tmp2{no_ovf};
        tmp2 <<= 1U;
        TEST_ASSERT(tmp2 == ref2);
    }

    // shift_right: 0, neg, >= bit_length, self-alias sizes 1, 2, 4, 6, limb_shift 0/1, bit_shift 0/1
    for (const std::size_t len : {1U, 2U, 4U, 6U}) {
        bigint orig{make_pattern_bigint(len, 70ULL + len)};
        for (const std::size_t sh : {std::size_t{0}, std::size_t{1}, std::size_t{63}, std::size_t{64}, std::size_t{65}, len * std::size_t{64}}) {
            bigint ref;
            BigIntCore::shift_right(ref, orig, sh);
            bigint tmp{orig};
            tmp >>= sh;
            TEST_ASSERT(tmp == ref);
        }
        bigint neg{-orig};
        bigint neg_r{neg >> 5};
        TEST_ASSERT(neg_r == ((-orig - 1) >> 5) || neg_r < 0);
    }
    bigint one{1};
    one >>= 1;
    TEST_ASSERT(one.is_zero());
    bigint two_limbs{bigint{1} << 64};
    two_limbs >>= 1;
    TEST_ASSERT(two_limbs == (bigint{1} << 63));
    bigint four_limbs{bigint{1} << 192};
    four_limbs >>= 1;
    TEST_ASSERT(four_limbs == (bigint{1} << 191));
    bigint six_limbs{bigint{1} << 320};
    six_limbs >>= 64;
    TEST_ASSERT(six_limbs == (bigint{1} << 256));
    bigint neg_six{-six_limbs};
    neg_six >>= 64;
    TEST_ASSERT(neg_six < 0);

    // bitwise_not: 0, pos all-ones (triggers carry growth), pos mixed, neg all-zero-low, self-alias
    bigint bn;
    BigIntCore::bitwise_not(bn, z);
    TEST_ASSERT(bn == -1);
    bigint all_ff;
    all_ff.resize(5, 0xFFFFFFFFFFFFFFFFULL);
    all_ff.m_sign = 1;
    bigint all_ff_copy{all_ff};
    BigIntCore::bitwise_not(all_ff_copy, all_ff_copy);
    TEST_ASSERT(all_ff_copy == -(all_ff + 1));
    bigint neg_pow2{-(bigint{1} << 128)};
    bigint np2_copy{neg_pow2};
    BigIntCore::bitwise_not(np2_copy, np2_copy);
    TEST_ASSERT(np2_copy == (bigint{1} << 128) - 1);
    BigIntCore::bitwise_not(bn, neg_pow2);
    TEST_ASSERT(bn == np2_copy);
    BigIntCore::bitwise_not(bn, all_ff);
    TEST_ASSERT(bn == all_ff_copy);
    bigint mixed_pos{make_pattern_bigint(6, 123ULL)};
    mixed_pos.as_span()[0] = 0x55ULL;
    bigint mp_copy{mixed_pos};
    BigIntCore::bitwise_not(mp_copy, mp_copy);
    TEST_ASSERT(mp_copy == -(mixed_pos + 1));
    BigIntCore::bitwise_not(bn, mixed_pos);
    TEST_ASSERT(bn == mp_copy);

    // bitwise_and / or / xor: all sign combos, zero, self-alias &res==&a and &res==&b, sizes 1,2,4,5,9
    for (const std::size_t len : {1U, 2U, 4U, 5U, 9U}) {
        bigint a{make_pattern_bigint(len, 1000ULL + len)};
        bigint b{make_pattern_bigint(len, 2000ULL + len)};
        bigint c{make_pattern_bigint(len + 2U, 3000ULL + len)};
        bigint out;

        // &res == &a and &res == &b
        bigint ta{a}, tb{b}, tc{c};
        BigIntCore::bitwise_and(out, a, b);
        BigIntCore::bitwise_and(ta, ta, b);
        BigIntCore::bitwise_and(tb, a, tb);
        TEST_ASSERT(ta == out && tb == out);

        // zero result via AND
        bigint zero_and{a};
        BigIntCore::bitwise_and(zero_and, zero_and, z);
        TEST_ASSERT(zero_and.is_zero());
        if (len <= 4U) {
            bigint mask;
            mask.resize(len, 0ULL);
            mask.m_sign = 1;
            // force non-zero mask that clears all bits in a
            bigint m1{bigint{1} << (len * 64U - 1U)};
            bigint m2{bigint{1}};
            BigIntCore::bitwise_and(m1, m1, m2);
            TEST_ASSERT(m1.is_zero());
        }

        // OR
        ta = a; tb = b; tc = c;
        BigIntCore::bitwise_or(out, a, b);
        BigIntCore::bitwise_or(ta, ta, b);
        BigIntCore::bitwise_or(tb, a, tb);
        TEST_ASSERT(ta == out && tb == out);
        bigint out_ac;
        BigIntCore::bitwise_or(out_ac, a, c);
        ta = a;
        BigIntCore::bitwise_or(ta, ta, c);
        tb = a;
        BigIntCore::bitwise_or(tb, c, tb);
        TEST_ASSERT(ta == out_ac && tb == out_ac);
        BigIntCore::bitwise_or(out, z, a);
        TEST_ASSERT(out == a);
        BigIntCore::bitwise_or(out, a, z);
        TEST_ASSERT(out == a);

        // XOR
        ta = a; tb = b;
        BigIntCore::bitwise_xor(out, a, b);
        BigIntCore::bitwise_xor(ta, ta, b);
        BigIntCore::bitwise_xor(tb, a, tb);
        TEST_ASSERT(ta == out && tb == out);
        bigint out_xc;
        BigIntCore::bitwise_xor(out_xc, a, c);
        ta = a;
        BigIntCore::bitwise_xor(ta, ta, c);
        tb = a;
        BigIntCore::bitwise_xor(tb, c, tb);
        TEST_ASSERT(ta == out_xc && tb == out_xc);
        bigint self_x{a};
        BigIntCore::bitwise_xor(self_x, self_x, a);
        TEST_ASSERT(self_x.is_zero());
        BigIntCore::bitwise_xor(out, z, a);
        TEST_ASSERT(out == a);
        BigIntCore::bitwise_xor(out, a, z);
        TEST_ASSERT(out == a);

        // Signed combos (+,-), (-,+), (-,-) with self-aliasing
        bigint na{-a}, nb{-b}, nc{-c};
        BigIntCore::bitwise_and(out, a, nc);
        ta = a;
        BigIntCore::bitwise_and(ta, ta, nc);
        TEST_ASSERT(ta == out);
        BigIntCore::bitwise_and(out, na, b);
        BigIntCore::bitwise_and(out, na, nb);
        BigIntCore::bitwise_or(out, a, nb);
        BigIntCore::bitwise_or(out, na, b);
        BigIntCore::bitwise_or(out, na, nb);
        BigIntCore::bitwise_xor(out, a, nb);
        BigIntCore::bitwise_xor(out, na, b);
        BigIntCore::bitwise_xor(out, na, nb);
    }

    // Compound operators &=, |=, ^= across sizes 1, 2, 4, 9 (equal and unequal sizes) + negative
    for (const std::size_t len : {1U, 2U, 4U, 9U}) {
        bigint a{make_pattern_bigint(len, 500ULL + len)};
        bigint b{make_pattern_bigint(len, 600ULL + len)};
        bigint c{make_pattern_bigint(len + 3U, 700ULL + len)};
        bigint x;
        x = a; x &= b; TEST_ASSERT(x == (a & b));
        x = a; x &= a; TEST_ASSERT(x == a);
        x = a; x |= b; TEST_ASSERT(x == (a | b));
        x = a; x |= c; TEST_ASSERT(x == (a | c));
        x = c; x |= a; TEST_ASSERT(x == (c | a));
        x = z; x |= a; TEST_ASSERT(x == a);
        x = a; x |= z; TEST_ASSERT(x == a);
        x = a; x ^= b; TEST_ASSERT(x == (a ^ b));
        x = a; x ^= a; TEST_ASSERT(x.is_zero());
        x = a; x ^= c; TEST_ASSERT(x == (a ^ c));
        x = c; x ^= a; TEST_ASSERT(x == (c ^ a));
        x = z; x ^= a; TEST_ASSERT(x == a);
        x = a; x ^= z; TEST_ASSERT(x == a);
        x = -a; x &= b; x |= -b; x ^= b;
    }

    // Negative shift throws
    expect_throws([]() { bigint x{1}; x <<= -1; }, "bigint <<= -1");
    expect_throws([]() { bigint x{1}; x >>= -1; }, "bigint >>= -1");
    expect_throws([]() { bigint x{1}; (void)(x << -1); }, "bigint << -1");
    expect_throws([]() { bigint x{1}; (void)(x >> -1); }, "bigint >> -1");
}

auto test_multiplication_edges() -> void {
    // mul_schoolbook_raw: empty, 1x1, a.size() > b.size(), zero limb inside a
    std::array<std::uint64_t, 8> out{};
    BigIntCore::mul_schoolbook_raw(out, std::span<const std::uint64_t>{}, std::span<const std::uint64_t>{out}.subspan(0, 2));
    std::array<std::uint64_t, 1> s1{7ULL};
    BigIntCore::mul_schoolbook_raw(out, s1, s1);
    TEST_ASSERT(out[0] == 49ULL && out[1] == 0ULL);
    std::array<std::uint64_t, 3> big{1ULL, 0ULL, 2ULL};
    std::array<std::uint64_t, 2> sml{3ULL, 4ULL};
    BigIntCore::mul_schoolbook_raw(out, big, sml);
    TEST_ASSERT(out[0] == 3ULL);

    // ScratchArena: allocate(0), multi-chunk, reuse chunk, oversized chunk, Scope(arena, false)
    {
        auto& arena{BigIntCore::ScratchArena::instance()};
        {
            const BigIntCore::ScratchArena::Scope inactive{arena, false};
            const BigIntCore::ScratchArena::Scope active{arena, true};
            auto sp0{arena.allocate(0U)};
            TEST_ASSERT(sp0.size() == 1U);
            auto sp1{arena.allocate(70000U)}; // larger than DEFAULT_CHUNK_SIZE
            TEST_ASSERT(sp1.size() == 70000U);
            auto sp2{arena.allocate(70000U)}; // forces second chunk
            TEST_ASSERT(sp2.size() == 70000U);
        }
        {
            const BigIntCore::ScratchArena::Scope active2{arena, true};
            auto sp3{arena.allocate(10U)};     // reuses first chunk
            auto sp4{arena.allocate(80000U)};  // forces growing existing second chunk
            TEST_ASSERT(sp3.size() == 10U && sp4.size() == 80000U);
        }
    }

    // mul_schoolbook: zero, self-alias, normal
    bigint z{0}, a5{make_pattern_bigint(5, 11ULL)}, b5{make_pattern_bigint(5, 22ULL)};
    bigint res;
    BigIntCore::mul_schoolbook(res, z, a5);
    TEST_ASSERT(res.is_zero());
    BigIntCore::mul_schoolbook(res, a5, z);
    TEST_ASSERT(res.is_zero());
    bigint sa{a5};
    BigIntCore::mul_schoolbook(sa, sa, a5);
    BigIntCore::mul_schoolbook(res, a5, a5);
    TEST_ASSERT(sa == res);

    // mul_single_limb: 0, 1, self-alias, carry/no-carry
    BigIntCore::mul_single_limb(res, a5, 0ULL, 1);
    TEST_ASSERT(res.is_zero());
    BigIntCore::mul_single_limb(res, a5, 1ULL, -1);
    TEST_ASSERT(res == -a5);
    bigint sl_self{a5};
    BigIntCore::mul_single_limb(sl_self, sl_self, 1ULL, 1);
    TEST_ASSERT(sl_self == a5);
    BigIntCore::mul_single_limb(sl_self, sl_self, 2ULL, 1);
    TEST_ASSERT(sl_self == a5 * 2);

    // mul_karatsuba: below threshold, self-alias, zero high/low parts, negative diff
    BigIntCore::mul_karatsuba(res, a5, b5);
    TEST_ASSERT(res == a5 * b5);
    bigint k20{make_pattern_bigint(20, 33ULL)};
    bigint k20_self{k20};
    BigIntCore::mul_karatsuba(k20_self, k20_self, k20_self);
    TEST_ASSERT(k20_self == k20 * k20);
    // Construct a where a0 > a1 and b where b0 < b1 (s_p < 0), plus a0 == a1 (s_p == 0)
    bigint ka; ka.resize(20, 0ULL); ka.as_span()[0] = 9ULL; ka.as_span()[10] = 1ULL; ka.m_sign = 1;
    bigint kb; kb.resize(20, 0ULL); kb.as_span()[0] = 1ULL; kb.as_span()[10] = 9ULL; kb.m_sign = 1;
    bigint kc; kc.resize(20, 0ULL); kc.as_span()[0] = 5ULL; kc.as_span()[10] = 5ULL; kc.m_sign = 1;
    BigIntCore::mul_karatsuba(res, ka, kb);
    TEST_ASSERT(res == ka * kb);
    BigIntCore::mul_karatsuba(res, kc, ka);
    TEST_ASSERT(res == kc * ka);

    // mul_toom3: below threshold, self-alias, s_a < 0 / s_b < 0 / s_vm1 < 0, huge ev_sz > 256
    BigIntCore::mul_toom3(res, k20, k20);
    TEST_ASSERT(res == k20 * k20);
    bigint t70{make_pattern_bigint(70, 44ULL)};
    bigint t70_self{t70};
    BigIntCore::mul_toom3(t70_self, t70_self, t70_self);
    TEST_ASSERT(t70_self == t70 * t70);
    // Force s_a = -1 (a1 > a0 + a2) and s_b = +1 (b1 < b0 + b2) so s_vm1 = -1
    bigint ta; ta.resize(72, 0ULL); ta.as_span()[0] = 1ULL; ta.as_span()[24] = 100ULL; ta.as_span()[48] = 1ULL; ta.m_sign = 1;
    bigint tb; tb.resize(72, 0ULL); tb.as_span()[0] = 100ULL; tb.as_span()[24] = 1ULL; tb.as_span()[48] = 100ULL; tb.m_sign = 1;
    bigint ref_ab;
    BigIntCore::mul_schoolbook(ref_ab, ta, tb);
    BigIntCore::mul_toom3(res, ta, tb);
    TEST_ASSERT(res == ref_ab);
    BigIntCore::mul_toom3(res, tb, ta);
    TEST_ASSERT(res == ref_ab);
    BigIntCore::mul_toom3(res, ta, ta);
    bigint ref_aa;
    BigIntCore::mul_schoolbook(ref_aa, ta, ta);
    TEST_ASSERT(res == ref_aa);

    // Unbalanced Block Karatsuba via mul_core (including self-alias & b.size() > a.size() & rem < 4)
    bigint u20{make_pattern_bigint(20, 55ULL)};
    bigint u62{make_pattern_bigint(62, 66ULL)};
    bigint u_ref;
    BigIntCore::mul_schoolbook(u_ref, u20, u62);
    BigIntCore::mul_core(res, u20, u62);
    TEST_ASSERT(res == u_ref);
    bigint u_self{u20};
    BigIntCore::mul_core(u_self, u_self, u62);
    TEST_ASSERT(u_self == u_ref);
    // Force mul_block_karatsuba_raw with b_len < 4 and empty
    std::vector<std::uint64_t> bk_out(100, 0ULL);
    std::vector<std::uint64_t> bk_scratch(1024, 0ULL);
    BigIntCore::mul_block_karatsuba_raw(bk_out, a5.as_span().subspan(0, 3), u20.as_span(), bk_scratch);
    BigIntCore::mul_dispatch_raw(bk_out, std::span<const std::uint64_t>{}, u20.as_span(), bk_scratch);

    // mul_signed with 0 and 1-limb
    BigIntCore::mul_signed(res, z, u20);
    TEST_ASSERT(res.is_zero());
    BigIntCore::mul_signed(res, bigint{5}, bigint{-7});
    TEST_ASSERT(res == -35);

    // mul_limbs_raw / sub_limbs_raw / add_limbs_raw / shift_left_bits_raw
    std::array<std::uint64_t, 4> m_dst{};
    std::array<std::uint64_t, 2> ma{0xFFFFFFFFFFFFFFFFULL, 0xFFFFFFFFFFFFFFFFULL};
    std::array<std::uint64_t, 1> mb{1ULL};
    TEST_ASSERT(BigIntCore::add_limbs_raw(m_dst, ma, mb) == 3U);
    TEST_ASSERT(BigIntCore::sub_limbs_raw(m_dst, m_dst, std::span<const std::uint64_t>{ma}) == 1U);
    TEST_ASSERT(BigIntCore::shift_left_bits_raw(m_dst, std::span<const std::uint64_t>{}, 3U) == 0U);
    TEST_ASSERT(BigIntCore::shift_left_bits_raw(m_dst, mb, 1U) == 1U);
}

auto test_division_edges() -> void {
    bigint z{0};
    bigint q, r;

    // div_knuth_raw edge cases: v_len==0, u_len==0, u<v, cmp<0, cmp==0, v_len==1 with/without q_out/r_out
    std::array<std::uint64_t, 64> scratch{};
    std::array<std::uint64_t, 8> q_buf{}, r_buf{};
    std::size_t ql{99}, rl{99};
    std::array<std::uint64_t, 2> u2{10ULL, 0ULL}, v2{20ULL, 0ULL}, v1{3ULL, 0ULL};
    BigIntCore::div_knuth_raw(q_buf, &ql, r_buf, &rl, u2, std::span<const std::uint64_t>{}, scratch);
    BigIntCore::div_knuth_raw(q_buf, &ql, r_buf, &rl, std::span<const std::uint64_t>{}, v2, scratch);
    TEST_ASSERT(ql == 0U && rl == 0U);
    BigIntCore::div_knuth_raw(q_buf, &ql, r_buf, &rl, u2, v2, scratch);
    TEST_ASSERT(ql == 0U && rl == 2U);
    BigIntCore::div_knuth_raw(q_buf, &ql, r_buf, &rl, u2, u2, scratch);
    TEST_ASSERT(ql == 1U && q_buf[0] == 1ULL && rl == 0U);
    BigIntCore::div_knuth_raw(std::span<std::uint64_t>{}, &ql, std::span<std::uint64_t>{}, &rl, u2, std::span<const std::uint64_t>{v1}.subspan(0, 1), scratch);
    TEST_ASSERT(ql == 0U && rl == 1U);
    BigIntCore::div_knuth_raw(q_buf, &ql, r_buf, &rl, u2, std::span<const std::uint64_t>{v1}.subspan(0, 1), scratch);
    TEST_ASSERT(ql == 1U && q_buf[0] == 3ULL && rl == 1U && r_buf[0] == 1ULL);

    // Knuth D: s == 0 (high bit set), u_hi == v_hi
    bigint v_norm; v_norm.resize(3, 0ULL); v_norm.as_span()[2] = 0x8000000000000000ULL; v_norm.as_span()[1] = 0xFFFFFFFFFFFFFFFFULL; v_norm.as_span()[0] = 1ULL; v_norm.m_sign = 1;
    bigint u_norm; u_norm.resize(5, 0xFFFFFFFFFFFFFFFFULL); u_norm.as_span()[4] = 0x8000000000000000ULL; u_norm.m_sign = 1;
    BigIntCore::div_mod_core_knuth(&q, &r, u_norm, v_norm);
    TEST_ASSERT(q * v_norm + r == u_norm && r >= 0 && r < v_norm);

    // div_mod_core_knuth: div0, u==0, u<v, cmp==0, total_scratch > 512
    expect_throws([&]() { BigIntCore::div_mod_core_knuth(&q, &r, u_norm, z); }, "knuth div0");
    BigIntCore::div_mod_core_knuth(&q, &r, z, v_norm);
    TEST_ASSERT(q.is_zero() && r.is_zero());
    BigIntCore::div_mod_core_knuth(&q, &r, v_norm, u_norm);
    TEST_ASSERT(q.is_zero() && r == v_norm);
    BigIntCore::div_mod_core_knuth(&q, &r, v_norm, v_norm);
    TEST_ASSERT(q == 1 && r.is_zero());
    bigint u_huge{make_pattern_bigint(400, 101ULL)};
    bigint v_huge{make_pattern_bigint(200, 202ULL)};
    BigIntCore::div_mod_core_knuth(&q, &r, u_huge, v_huge);
    TEST_ASSERT(q * v_huge + r == u_huge);

    // div_mod_core: div0, u==0, cmp<0, cmp==0, single limb with rem==0
    expect_throws([&]() { BigIntCore::div_mod_core(&q, &r, u_norm, z); }, "core div0");
    BigIntCore::div_mod_core(&q, &r, z, v_norm);
    TEST_ASSERT(q.is_zero() && r.is_zero());
    BigIntCore::div_mod_core(&q, &r, v_norm, u_norm);
    TEST_ASSERT(q.is_zero() && r == v_norm);
    BigIntCore::div_mod_core(&q, &r, v_norm, v_norm);
    TEST_ASSERT(q == 1 && r.is_zero());
    BigIntCore::div_mod_core(&q, &r, bigint{12}, bigint{4});
    TEST_ASSERT(q == 3 && r.is_zero());

    // Burnikel-Ziegler wrappers: bz_div3by2, bz_div2by1 (both < threshold and >= threshold), sigma==0, sigma_bits==0
    bigint b32{make_pattern_bigint(32, 303ULL)};
    b32.as_span()[31] |= (1ULL << 63U); // already normalized, sigma == 0
    bigint a96{make_pattern_bigint(96, 404ULL)};
    BigIntCore::div_qr(q, r, a96, b32);
    TEST_ASSERT(q * b32 + r == a96 && r < b32);

    // sigma > 0 and sigma_bits == 0 (v has 33 limbs, n=64, sigma=31 limbs)
    bigint b33{make_pattern_bigint(33, 505ULL)};
    b33.as_span()[32] = 0x8000000000000000ULL;
    bigint a100{make_pattern_bigint(100, 606ULL)};
    BigIntCore::div_qr(q, r, a100, b33);
    TEST_ASSERT(q * b33 + r == a100 && r < b33);

    // Exact multiple -> r == 0 in BZ path
    bigint mult_bz{b32 * make_pattern_bigint(40, 707ULL)};
    BigIntCore::div_qr(q, r, mult_bz, b32);
    TEST_ASSERT(r.is_zero());

    // bz_div2by1 fallback (< threshold & odd)
    BigIntCore::bz_div2by1(&q, &r, u_norm, v_norm);
    TEST_ASSERT(q * v_norm + r == u_norm);
    bigint b33_any{make_pattern_bigint(33, 808ULL)};
    bigint a66{make_pattern_bigint(66, 909ULL)};
    BigIntCore::bz_div2by1(&q, &r, a66, b33_any);
    TEST_ASSERT(q * b33_any + r == a66);

    // bz_div3by2_raw empty a, a_hi empty, a_hi_ge_b1_beta_k
    auto& arena{BigIntCore::ScratchArena::instance()};
    const BigIntCore::ScratchArena::Scope scope{arena};
    auto bz_q{arena.allocate(33U)};
    auto bz_r{arena.allocate(66U)};
    std::size_t bql{0}, brl{0};
    BigIntCore::bz_div3by2_raw(bz_q, &bql, bz_r, &brl, std::span<const std::uint64_t>{}, b32.as_span(), 16U, arena);
    TEST_ASSERT(bql == 0U && brl == 0U);
    BigIntCore::bz_div2by1_raw(bz_q, &bql, bz_r, &brl, std::span<const std::uint64_t>{}, b32.as_span(), 32U, arena);
    TEST_ASSERT(bql == 0U && brl == 0U);
    // a < beta^k -> a_hi empty
    BigIntCore::bz_div3by2_raw(bz_q, &bql, bz_r, &brl, b32.as_span().subspan(0, 8), b32.as_span(), 16U, arena);
    TEST_ASSERT(bql == 0U && brl == 8U);
    // a_hi_ge_b1_beta_k with high half == b1
    bigint bz_a;
    bz_a.resize(48, 0ULL);
    for (std::size_t i{0}; i < 16U; ++i) {
        bz_a.as_span()[32U + i] = b32.as_span()[16U + i];
    }
    bz_a.as_span()[0] = 7ULL;
    bz_a.m_sign = 1;
    BigIntCore::bz_div3by2_raw(bz_q, &bql, bz_r, &brl, bz_a.as_span(), b32.as_span(), 16U, arena);
    TEST_ASSERT(bql == 16U);

    // High-level bz_div3by2 wrapper
    BigIntCore::bz_div3by2(&q, &r, bz_a, b32, 16U);
    TEST_ASSERT(q * b32 + r == bz_a);

    // Signed div_qr_signed / div_mod_signed / div_r
    BigIntCore::div_r(r, bigint{17}, bigint{5});
    TEST_ASSERT(r == 2);
    BigIntCore::div_q(q, bigint{17}, bigint{5});
    TEST_ASSERT(q == 3);
    BigIntCore::div_mod_signed(q, r, bigint{-17}, bigint{5});
    TEST_ASSERT(q == -3 && r == -2);
    BigIntCore::div_qr_signed(q, r, bigint{17}, bigint{-5});
    TEST_ASSERT(q == -3 && r == 2);
    BigIntCore::div_qr_signed(q, r, bigint{-17}, bigint{-5});
    TEST_ASSERT(q == 3 && r == -2);
}

auto test_string_conversion_edges() -> void {
    // digits10_u64 across all 20 lengths 1..20
    std::uint64_t val{1ULL};
    for (std::size_t d{1}; d <= 19U; ++d) {
        TEST_ASSERT(BigIntCore::digits10_u64(val) == d);
        if (d < 19U) {
            val *= 10ULL;
        }
    }
    TEST_ASSERT(BigIntCore::digits10_u64(10000000000000000000ULL) == 20U);

    // format_uint64_to_buf: 0 & multi-digit
    std::array<char, 24> fbuf{};
    TEST_ASSERT(BigIntCore::format_uint64_to_buf(fbuf, 0ULL) == 1U && fbuf[0] == '0');
    const std::size_t n_written{BigIntCore::format_uint64_to_buf(fbuf, 9876543210ULL)};
    TEST_ASSERT(std::string_view(fbuf.data(), n_written) == "9876543210");

    // from_string_constexpr called directly at runtime to hit all branches
    bigint ce_res;
    expect_throws([&]() { BigIntCore::from_string_constexpr(ce_res, ""); }, "ce empty");
    expect_throws([&]() { BigIntCore::from_string_constexpr(ce_res, "+"); }, "ce sign only");
    expect_throws([&]() { BigIntCore::from_string_constexpr(ce_res, "-12a"); }, "ce bad char");
    BigIntCore::from_string_constexpr(ce_res, "0000");
    TEST_ASSERT(ce_res.is_zero());
    BigIntCore::from_string_constexpr(ce_res, "+12345");
    TEST_ASSERT(ce_res == 12345);
    BigIntCore::from_string_constexpr(ce_res, "-987654321098765432109876543210");
    TEST_ASSERT(ce_res.to_string() == "-987654321098765432109876543210");

    // from_string_runtime edge cases
    expect_throws([]() { (void)bigint::from_string(""); }, "rt empty");
    expect_throws([]() { (void)bigint::from_string("-"); }, "rt minus only");
    expect_throws([]() { (void)bigint::from_string("12x"); }, "rt bad char");
    TEST_ASSERT(bigint::from_string("00000").is_zero());
    TEST_ASSERT(bigint::from_string("-00000").is_zero());
    TEST_ASSERT(bigint::from_string("+42") == 42);

    // Huge string (> 2500 digits) to hit Pow10Cache lazy expansion (k >= PRECOMPUTED_LEVELS) and format_padded_dc
    std::string huge_str(3000U, '9');
    huge_str[0] = '-';
    bigint huge{huge_str};
    TEST_ASSERT(huge.to_string() == huge_str);

    // extract_chunks_basecase: zero and > 128 limbs
    std::array<std::uint64_t, 4> small_chunks{};
    BigIntCore::extract_chunks_basecase(bigint{0}, small_chunks);
    TEST_ASSERT(small_chunks[0] == 0ULL);
    bigint big140{make_pattern_bigint(140, 12345ULL)};
    std::vector<std::uint64_t> many_chunks(16U, 0ULL);
    BigIntCore::extract_chunks_basecase(big140, many_chunks);
    TEST_ASSERT(many_chunks[0] != 0ULL || many_chunks[1] != 0ULL);

    // format_unpadded_dc(0) and to_string(0/neg/1-limb/<=16/>16)
    std::array<char, 4> zbuf{};
    TEST_ASSERT(BigIntCore::format_unpadded_dc(zbuf, bigint{0}) == 1U && zbuf[0] == '0');
    TEST_ASSERT(bigint{0}.to_string() == "0");
    TEST_ASSERT(bigint{-7}.to_string() == "-7");
    TEST_ASSERT(bigint{7}.to_string() == "7");
    TEST_ASSERT((bigint{1} << 200).to_string() == (-(bigint{1} << 200)).to_string().substr(1));

    // Dynamic pow10 beyond Pow10Cache::MAX_LEVELS (k = 13 triggers loop body)
    // Wait: compute_pow10_dynamic(13) computes 10^(19 * 2^13) (~155,648 digits), fast (~15 ms) — let's verify
    const auto dp{BigIntCore::compute_pow10_dynamic(BigIntCore::Pow10Cache::MAX_LEVELS)};
    TEST_ASSERT(dp.size() > 1000U);
}

auto test_bigint_facade_and_math_edges() -> void {
    // bool ctor, nullptr C-str ctor, try_from_string, try_from_binary_string
    bigint bt{true};
    bigint bf{false};
    TEST_ASSERT(bt == 1 && bf == 0);
    expect_throws([]() { bigint bad{static_cast<const char*>(nullptr)}; (void)bad; }, "nullptr cstr");

    TEST_ASSERT(bigint::try_from_string("").error() == BigIntError::EmptyInput);
    TEST_ASSERT(bigint::try_from_string("+").error() == BigIntError::InvalidFormat);
    TEST_ASSERT(bigint::try_from_string("12a").error() == BigIntError::InvalidFormat);
    TEST_ASSERT(*bigint::try_from_string("-123") == -123);

    TEST_ASSERT(bigint::try_from_binary_string("").error() == BigIntError::EmptyInput);
    TEST_ASSERT(bigint::try_from_binary_string("-").error() == BigIntError::InvalidFormat);
    TEST_ASSERT(bigint::try_from_binary_string("0b").error() == BigIntError::InvalidFormat);
    TEST_ASSERT(bigint::try_from_binary_string("0B102").error() == BigIntError::InvalidFormat);
    TEST_ASSERT(*bigint::try_from_binary_string("-0b0000") == 0);
    TEST_ASSERT(*bigint::try_from_binary_string("+0B1010") == 10);
    expect_throws([]() { (void)bigint::from_binary_string(""); }, "from_binary_string empty");
    expect_throws([]() { (void)bigint::from_binary_string("xyz"); }, "from_binary_string invalid");

    // try_to_int64 / try_to_uint64 / operator int64_t / operator double
    const bigint i64_min{std::numeric_limits<std::int64_t>::min()};
    const bigint i64_max{std::numeric_limits<std::int64_t>::max()};
    const bigint u64_max{std::numeric_limits<std::uint64_t>::max()};
    const bigint too_big{bigint{1} << 128};
    TEST_ASSERT(*bigint{0}.try_to_int64() == 0);
    TEST_ASSERT(*i64_min.try_to_int64() == std::numeric_limits<std::int64_t>::min());
    TEST_ASSERT(*i64_max.try_to_int64() == std::numeric_limits<std::int64_t>::max());
    TEST_ASSERT(u64_max.try_to_int64().error() == BigIntError::Overflow);
    TEST_ASSERT((-u64_max).try_to_int64().error() == BigIntError::Overflow);
    TEST_ASSERT(too_big.try_to_int64().error() == BigIntError::Overflow);
    TEST_ASSERT(static_cast<std::int64_t>(i64_min) == std::numeric_limits<std::int64_t>::min());
    TEST_ASSERT(static_cast<std::int64_t>(bigint{0}) == 0);
    TEST_ASSERT(static_cast<std::uint64_t>(bigint{0}) == 0ULL);
    TEST_ASSERT(*bigint{0}.try_to_uint64() == 0ULL);
    TEST_ASSERT((*u64_max.try_to_uint64()) == std::numeric_limits<std::uint64_t>::max());
    TEST_ASSERT(i64_min.try_to_uint64().error() == BigIntError::NegativeInput);
    TEST_ASSERT(too_big.try_to_uint64().error() == BigIntError::Overflow);
    TEST_ASSERT(static_cast<double>(bigint{0}) == 0.0);
    TEST_ASSERT(static_cast<double>(bigint{-42}) == -42.0);
    TEST_ASSERT(bigint{0}.to_binary_string() == "0");

    // bitset<0> and bitset<130> zero/non-zero
    std::bitset<0> bs0;
    TEST_ASSERT(numeric::to_bigint(bs0).is_zero());
    TEST_ASSERT(numeric::to_bitset<0>(bigint{42}).size() == 0U);
    std::bitset<130> bs_zero;
    TEST_ASSERT(numeric::to_bigint(bs_zero).is_zero());

    // Compound += / -= / *= / /= / %= edge cases (carry growth, negative, zero, multi-limb)
    bigint p1{std::numeric_limits<std::uint64_t>::max()};
    p1 += bigint{1};
    TEST_ASSERT(p1.size() == 2U);
    bigint p2{(bigint{1} << 128) - 1};
    p2 += bigint{1};
    TEST_ASSERT(p2.size() == 3U);
    bigint m1{5};
    m1 -= bigint{5};
    TEST_ASSERT(m1.is_zero());
    bigint m2{bigint{1} << 64};
    m2 -= bigint{1};
    TEST_ASSERT(m2.size() == 1U);
    bigint m3{(bigint{1} << 64) + 5};
    m3 -= ((bigint{1} << 64) + 5);
    TEST_ASSERT(m3.is_zero());
    bigint m4{bigint{1} << 64};
    m4 -= (bigint{1} << 64);
    TEST_ASSERT(m4.is_zero());
    bigint mul_z{0};
    mul_z *= bigint{5};
    TEST_ASSERT(mul_z.is_zero());
    bigint mul_x{5};
    mul_x *= bigint{0};
    TEST_ASSERT(mul_x.is_zero());
    bigint mul_big{make_pattern_bigint(10, 88ULL)};
    mul_big *= make_pattern_bigint(10, 99ULL);
    TEST_ASSERT(mul_big.size() >= 19U);
    expect_throws([]() { bigint x{1}; x /= bigint{0}; }, "div_assign 0");
    expect_throws([]() { bigint x{1}; x %= bigint{0}; }, "mod_assign 0");
    bigint dz{0};
    dz /= bigint{3};
    dz %= bigint{3};
    TEST_ASSERT(dz.is_zero());
    bigint dm{12};
    dm %= bigint{4};
    TEST_ASSERT(dm.is_zero());

    // Rvalue & friend operators coverage + std::format invalid spec + std::hash
    TEST_ASSERT((bigint{10} + bigint{5}) == 15);
    TEST_ASSERT((bigint{10} - bigint{5}) == 5);
    TEST_ASSERT((bigint{10} & bigint{6}) == 2);
    TEST_ASSERT((bigint{10} | bigint{5}) == 15);
    TEST_ASSERT((bigint{10} ^ bigint{6}) == 12);
    TEST_ASSERT((bigint{3} << 4) == 48);
    TEST_ASSERT((bigint{48} >> 4) == 3);
    TEST_ASSERT((5 + bigint{10}) == 15);
    TEST_ASSERT((15 - bigint{10}) == 5);
    TEST_ASSERT((bigint{10} + 5) == 15);
    TEST_ASSERT((bigint{15} - 10) == 5);
    TEST_ASSERT(std::format("{}", bigint{12345}) == "12345");
    std::hash<bigint> hasher;
    TEST_ASSERT(hasher(bigint{0}) == 0U);
    TEST_ASSERT(hasher(bigint{42}) != hasher(bigint{-42}));

    // Comparisons for 1, 2, 4, 6 limbs (positive & negative)
    for (const std::size_t len : {1U, 2U, 4U, 6U}) {
        bigint a;
        a.resize(len, 10ULL);
        a.m_sign = 1;
        bigint b{a};
        TEST_ASSERT(a == b && !(a < b) && !(-a < -b));
        b.as_span()[len - 1U] = 11ULL;
        TEST_ASSERT(a < b && -b < -a && a != b);
        b.as_span()[len - 1U] = 10ULL;
        b.as_span()[0] = 11ULL;
        TEST_ASSERT(a < b && -b < -a);
    }

    // BigIntMath edges
    TEST_ASSERT(numeric::try_isqrt(bigint{-1}).error() == BigIntError::NegativeInput);
    TEST_ASSERT(*numeric::try_isqrt(bigint{0}) == 0);
    TEST_ASSERT(*numeric::try_isqrt(bigint{1}) == 1);
    TEST_ASSERT(numeric::isqrt(bigint{144}) == 12);
    expect_throws([]() { (void)numeric::isqrt(bigint{-4}); }, "isqrt negative");

    TEST_ASSERT(numeric::icbrt(bigint{0}) == 0);
    TEST_ASSERT(numeric::icbrt(bigint{1}) == 1);
    TEST_ASSERT(numeric::icbrt(bigint{-27}) == -3);
    TEST_ASSERT(numeric::icbrt(bigint{1000}) == 10);

    // pow (unsigned, signed, BigInt)
    TEST_ASSERT(numeric::pow(bigint{5}, 0U) == 1);
    TEST_ASSERT(numeric::pow(bigint{0}, 5U) == 0);
    TEST_ASSERT(numeric::pow(bigint{1}, 5U) == 1);
    TEST_ASSERT(numeric::pow(bigint{-1}, 3U) == -1);
    TEST_ASSERT(numeric::pow(bigint{-1}, 4U) == 1);
    TEST_ASSERT(numeric::pow(bigint{1}, -5) == 1);
    TEST_ASSERT(numeric::pow(bigint{-1}, -3) == -1);
    TEST_ASSERT(numeric::pow(bigint{-1}, -4) == 1);
    expect_throws([]() { (void)numeric::pow(bigint{2}, -1); }, "pow signed neg");
    TEST_ASSERT(numeric::pow(bigint{2}, 0) == 1);
    TEST_ASSERT(numeric::pow(bigint{2}, 10) == 1024);

    TEST_ASSERT(numeric::pow(bigint{1}, bigint{-5}) == 1);
    TEST_ASSERT(numeric::pow(bigint{-1}, bigint{-3}) == -1);
    expect_throws([]() { (void)numeric::pow(bigint{2}, bigint{-1}); }, "pow bigint neg");
    TEST_ASSERT(numeric::pow(bigint{5}, bigint{0}) == 1);
    TEST_ASSERT(numeric::pow(bigint{0}, bigint{5}) == 0);
    TEST_ASSERT(numeric::pow(bigint{1}, bigint{5}) == 1);
    TEST_ASSERT(numeric::pow(bigint{-1}, bigint{5}) == -1);
    TEST_ASSERT(numeric::pow(bigint{2}, bigint{10}) == 1024);

    // gcd / lcm zero & negative
    TEST_ASSERT(numeric::gcd(bigint{-48}, bigint{-18}) == 6);
    TEST_ASSERT(numeric::gcd(bigint{0}, bigint{18}) == 18);
    TEST_ASSERT(numeric::lcm(bigint{0}, bigint{18}) == 0);
    TEST_ASSERT(numeric::lcm(bigint{18}, bigint{0}) == 0);
    TEST_ASSERT(numeric::lcm(bigint{-12}, bigint{-18}) == 36);

    // Constant proxy comparisons
    TEST_ASSERT(bigint::zero == bigint{0});
    TEST_ASSERT(bigint{1} == bigint::one);
    TEST_ASSERT(bigint::zero != bigint{1});
    TEST_ASSERT(bigint{0} != bigint::one);

    // Logical operators
    TEST_ASSERT((bigint{1} && bigint{2}) && !(bigint{0} && bigint{2}));
    TEST_ASSERT((bigint{1} || bigint{0}) && !(bigint{0} || bigint{0}));
    TEST_ASSERT((1 && bigint{2}) && (bigint{1} && 2));
    TEST_ASSERT((1 || bigint{0}) && (bigint{0} || 2));

    // Stream insertion
    std::ostringstream oss;
    oss << bigint{-98765};
    TEST_ASSERT(oss.str() == "-98765");
}

auto test_bigint_facade_and_math_edges_extra() -> void {
    // std::formatter parse colon and invalid specifier
    const bigint fv{12345};
    TEST_ASSERT(std::format("{:}", fv) == "12345");
    expect_throws([&]() {
        (void)std::vformat("{:x}", std::make_format_args(fv));
    }, "std::format invalid specifier");

    // Signed positive pow to cover uint64_t instantiation of pow<N, uint64_t>
    TEST_ASSERT(numeric::pow(bigint{5}, 0) == 1);
    TEST_ASSERT(numeric::pow(bigint{0}, 5) == 0);
    TEST_ASSERT(numeric::pow(bigint{1}, 5) == 1);
    TEST_ASSERT(numeric::pow(bigint{-1}, 3) == -1);
    TEST_ASSERT(numeric::pow(bigint{-1}, 4) == 1);
    TEST_ASSERT(numeric::pow(bigint{2}, 1) == 2);
    TEST_ASSERT(numeric::pow(bigint{2}, 2) == 4);
    TEST_ASSERT(numeric::pow(bigint{2}, 3) == 8);
    TEST_ASSERT(numeric::pow(bigint{1}, -2) == 1);
    TEST_ASSERT(numeric::pow(bigint{-1}, -2) == 1);
    TEST_ASSERT(numeric::pow(bigint{-1}, -1) == -1);

    // BigInt exp pow edge cases
    TEST_ASSERT(numeric::pow(bigint{1}, bigint{-2}) == 1);
    TEST_ASSERT(numeric::pow(bigint{-1}, bigint{-2}) == 1);
    TEST_ASSERT(numeric::pow(bigint{-1}, bigint{-1}) == -1);
    TEST_ASSERT(numeric::pow(bigint{-1}, bigint{4}) == 1);
    TEST_ASSERT(numeric::pow(bigint{3}, bigint{1}) == 3);
    TEST_ASSERT(numeric::pow(bigint{3}, bigint{2}) == 9);

    // icbrt / isqrt correction loops sweep
    for (int i{0}; i < 300; ++i) {
        const bigint x{i};
        const bigint s{numeric::isqrt(x)};
        TEST_ASSERT(s * s <= x && (s + 1) * (s + 1) > x);
        const bigint c{numeric::icbrt(x)};
        TEST_ASSERT(c * c * c <= x && (c + 1) * (c + 1) * (c + 1) > x);
    }
    const bigint big_sq{(bigint{1} << 128) - 1};
    const bigint sq_r{numeric::isqrt(big_sq)};
    TEST_ASSERT(sq_r * sq_r <= big_sq && (sq_r + 1) * (sq_r + 1) > big_sq);
    const bigint cb_r{numeric::icbrt(big_sq)};
    TEST_ASSERT(cb_r * cb_r * cb_r <= big_sq && (cb_r + 1) * (cb_r + 1) * (cb_r + 1) > big_sq);

    // 4-limb comparisons at every limb index (0, 1, 2, 3) for both positive and negative
    for (std::size_t idx{0}; idx < 4U; ++idx) {
        bigint a; a.resize(4, 10ULL); a.m_sign = 1;
        bigint b{a};
        b.as_span()[idx] = 11ULL;
        TEST_ASSERT(a < b && !(b < a) && a != b);
        TEST_ASSERT(-b < -a && !(-a < -b) && -a != -b);
    }
    // Same for BasicBigInt<2> and BasicBigInt<8>
    BasicBigInt<2> b2a{10}, b2b{20};
    b2a += b2b; b2a -= b2b; b2a *= b2b; b2a /= b2b; b2a %= b2b;
    b2a &= b2b; b2a |= b2b; b2a ^= b2b; b2a <<= 1; b2a >>= 1;
    TEST_ASSERT(b2a == 0 || b2a > 0);
    // Force reserve inside BasicBigInt<1>::operator+= carry, BasicBigInt<2>::operator+= 2-limb carry, BasicBigInt<2> |=, ^=
    BasicBigInt<1> s1{std::numeric_limits<std::uint64_t>::max()};
    s1 += BasicBigInt<1>{1};
    TEST_ASSERT(s1.size() == 2U);
    BasicBigInt<2> s2{(BasicBigInt<2>{1} << 128) - 1};
    s2 += BasicBigInt<2>{1};
    TEST_ASSERT(s2.size() == 3U);
    BasicBigInt<2> s2_small{1};
    BasicBigInt<2> s2_big{make_pattern_bigint(4, 777ULL)};
    s2_small |= s2_big;
    TEST_ASSERT(s2_small.size() == 4U);
    s2_small = BasicBigInt<2>{1};
    s2_small ^= s2_big;
    TEST_ASSERT(s2_small.size() == 4U);

    // 1-limb and 2-limb -= with rhs > lhs, and 2-limb -= shrinking to 1 limb
    bigint x1{3}; x1 -= bigint{10}; TEST_ASSERT(x1 == -7);
    bigint x2{(bigint{1} << 64) + 2}; x2 -= ((bigint{1} << 64) + 10); TEST_ASSERT(x2 == -8);
    bigint x3{(bigint{1} << 64) + 2}; x3 -= ((bigint{2} << 64) + 1); TEST_ASSERT(x3 < 0);
    bigint x4{(bigint{1} << 64) + 1}; x4 -= (bigint{1} << 64); TEST_ASSERT(x4 == 1);
    bigint x5{(bigint{1} << 64)}; x5 -= (bigint{1} << 64); TEST_ASSERT(x5.is_zero());

    // *= with BasicBigInt<1> forcing reserve
    BasicBigInt<1> m1{std::numeric_limits<std::uint64_t>::max()};
    m1 *= BasicBigInt<1>{2};
    TEST_ASSERT(m1.size() == 2U);
    BasicBigInt<1> m2{std::numeric_limits<std::uint64_t>::max()};
    m2 *= BasicBigInt<2>{(BasicBigInt<2>{1} << 64) + 2};
    TEST_ASSERT(m2.size() == 3U);

    // %= negative dividend with non-zero and zero remainder (1-limb rhs)
    bigint mn{-17}; mn %= bigint{5}; TEST_ASSERT(mn == -2);
    bigint mz{-15}; mz %= bigint{5}; TEST_ASSERT(mz.is_zero());

    // Division edge cases: Knuth D u_hi == v_hi with r_hat >= v_hi (1x & 2x q_hat adjust) and add-back
    bigint q, r;
    bigint v_k1; v_k1.resize(3, 0ULL);
    v_k1.as_span()[2] = 0x8000000000000000ULL;
    v_k1.as_span()[1] = 0xFFFFFFFFFFFFFFFFULL;
    v_k1.as_span()[0] = 0xFFFFFFFFFFFFFFFFULL;
    v_k1.m_sign = 1;
    bigint u_k1; u_k1.resize(4, 0ULL);
    u_k1.as_span()[3] = 0x8000000000000000ULL;
    u_k1.as_span()[2] = 0x0000000000000000ULL; // r_hat = 0 + v_hi >= v_hi!
    u_k1.as_span()[1] = 0x0000000000000000ULL;
    u_k1.as_span()[0] = 0x0000000000000000ULL;
    u_k1.m_sign = 1;
    BigIntCore::div_mod_core_knuth(&q, &r, u_k1, v_k1);
    TEST_ASSERT(q * v_k1 + r == u_k1 && r < v_k1);

    // u_hi == v_hi with 1-limb adjust (u_mid = 1, v_lo = 0xFFFFFFFFFFFFFFFF) -> hits lines 172-178
    bigint v_k2; v_k2.resize(3, 0ULL);
    v_k2.as_span()[2] = 0x8000000000000000ULL;
    v_k2.as_span()[1] = 0xFFFFFFFFFFFFFFFFULL;
    v_k2.as_span()[0] = 1ULL;
    v_k2.m_sign = 1;
    bigint u_k2; u_k2.resize(4, 0ULL);
    u_k2.as_span()[3] = 0x8000000000000000ULL;
    u_k2.as_span()[2] = 0x7FFFFFFFFFFFFFFEULL; // r_hat = 0xFFFFFFFFFFFFFFFE >= v_hi
    u_k2.as_span()[1] = 0ULL;
    u_k2.m_sign = 1;
    BigIntCore::div_mod_core_knuth(&q, &r, u_k2, v_k2);
    TEST_ASSERT(q * v_k2 + r == u_k2 && r < v_k2);

    // div_knuth_raw: u_len == v_len and u < v (cmp < 0)
    std::array<std::uint64_t, 64> sc{};
    std::array<std::uint64_t, 8> qb{}, rb{};
    std::size_t ql{0}, rl{0};
    std::array<std::uint64_t, 2> ua{5ULL, 1ULL}, vb{6ULL, 1ULL};
    BigIntCore::div_knuth_raw(qb, &ql, rb, &rl, ua, vb, sc);
    TEST_ASSERT(ql == 0U && rl == 2U);
    // div_knuth_raw: v_len == 1 with empty q_out, empty r_out, rem == 0
    std::array<std::uint64_t, 1> d_one{3ULL};
    std::array<std::uint64_t, 2> u_mul3{9ULL, 0ULL};
    BigIntCore::div_knuth_raw(std::span<std::uint64_t>{}, &ql, std::span<std::uint64_t>{}, &rl, u_mul3, d_one, sc);
    TEST_ASSERT(ql == 0U && rl == 0U);
    BigIntCore::div_knuth_raw(qb, &ql, std::span<std::uint64_t>{}, &rl, u_mul3, d_one, sc);
    TEST_ASSERT(ql == 1U && qb[0] == 3ULL && rl == 0U);
    // div_mod_core_knuth with u.size() == v.size() and u < v
    bigint u_eq_lt; u_eq_lt.resize(3, 1ULL); u_eq_lt.m_sign = 1;
    bigint v_eq_gt; v_eq_gt.resize(3, 2ULL); v_eq_gt.m_sign = 1;
    BigIntCore::div_mod_core_knuth(&q, &r, u_eq_lt, v_eq_gt);
    TEST_ASSERT(q.is_zero() && r == u_eq_lt);

    // bz_div2by1 high-level wrapper with EVEN n >= 32 (triggers lines 407-431!)
    bigint b32{make_pattern_bigint(32, 303ULL)};
    b32.as_span()[31] |= (1ULL << 63U);
    bigint a64{make_pattern_bigint(64, 404ULL)};
    a64.as_span()[63] = b32.as_span()[31] - 1ULL;
    BigIntCore::bz_div2by1(&q, &r, a64, b32);
    TEST_ASSERT(q * b32 + r == a64 && r < b32);
    BigIntCore::bz_div2by1(nullptr, nullptr, a64, b32);
    BigIntCore::bz_div3by2(nullptr, nullptr, a64.as_span().size() > 48U ? make_pattern_bigint(48, 505ULL) : a64, b32, 16U);

    // bz_div3by2_raw with q empty, r empty, and a_hi_len > 2*k
    auto& arena{BigIntCore::ScratchArena::instance()};
    const BigIntCore::ScratchArena::Scope sc_bz{arena};
    auto bz_q{arena.allocate(33U)};
    auto bz_r{arena.allocate(66U)};
    BigIntCore::bz_div3by2_raw(std::span<std::uint64_t>{}, &ql, std::span<std::uint64_t>{}, &rl,
                               a64.as_span(), b32.as_span(), 16U, arena);
    TEST_ASSERT(ql == 0U && rl == 0U);
    // Force a_hi_len > 2*k (a has 50 limbs, k=16 -> a_hi has 34 > 32 limbs)
    bigint a50{make_pattern_bigint(50, 606ULL)};
    BigIntCore::bz_div3by2_raw(bz_q, &ql, bz_r, &rl, a50.as_span(), b32.as_span(), 16U, arena);
    // bz_div2by1_raw with q empty and r empty
    BigIntCore::bz_div2by1_raw(std::span<std::uint64_t>{}, &ql, std::span<std::uint64_t>{}, &rl,
                               a64.as_span(), b32.as_span(), 32U, arena);
    TEST_ASSERT(ql == 0U && rl == 0U);

    // div_mod_core with Burnikel-Ziegler and q_out == nullptr or r_out == nullptr, plus sigma > 0 & sigma_bits > 0
    bigint b34{make_pattern_bigint(34, 707ULL)};
    b34.as_span()[33] = 0x0000000100000000ULL; // sigma_bits != 0
    bigint a105{make_pattern_bigint(105, 808ULL)};
    BigIntCore::div_q(q, a105, b34);
    BigIntCore::div_r(r, a105, b34);
    TEST_ASSERT(q * b34 + r == a105 && r < b34);
    // Exact multiple with sigma > 0 so r_cur_len <= limb_s triggers
    bigint b33_exact{make_pattern_bigint(33, 909ULL)};
    b33_exact.as_span()[32] = 1ULL;
    bigint m_exact{b33_exact * make_pattern_bigint(40, 111ULL)};
    BigIntCore::div_r(r, m_exact, b33_exact);
    TEST_ASSERT(r.is_zero());

    // StringConversion: hit ALL 20 decimal lengths via bigint::to_string() (1-limb & 2-limb top chunk)
    std::uint64_t p10{1ULL};
    for (std::size_t d{1}; d <= 19U; ++d) {
        TEST_ASSERT(bigint{p10}.to_string().size() == d);
        TEST_ASSERT((bigint{p10} * bigint{"10000000000000000000"}).to_string().size() == d + 19U);
        if (d < 19U) {
            p10 *= 10ULL;
        }
    }
    TEST_ASSERT(bigint{10000000000000000000ULL}.to_string().size() == 20U);

    // Trigger to_string() with > 16 limbs and exact power-of-ten boundary where k decrements
    const bigint pow10_1216{BigIntCore::Pow10Cache::instance().get_pow(6U)};
    const bigint just_below{pow10_1216 - 1};
    TEST_ASSERT(just_below.to_string().size() == 1216U);
    // Negative > 16 limbs
    TEST_ASSERT((-pow10_1216).to_string().front() == '-');
    // Parse string with > 20 chunks triggering multiple levels of Pow10Cache + carry inside parse_chunks_linear
    std::string s_big(400U, '9');
    TEST_ASSERT(bigint::from_string(s_big).to_string() == s_big);

    // Toom-3 edge: huge ev_sz > 256 (limbs > 768) triggers heap temp branch in mul_toom3_raw
    bigint h_a; h_a.resize(800, 0ULL);
    h_a.as_span()[0] = 1ULL; h_a.as_span()[267] = 100ULL; h_a.as_span()[534] = 1ULL; h_a.m_sign = 1;
    bigint h_b; h_b.resize(800, 0ULL);
    h_b.as_span()[0] = 100ULL; h_b.as_span()[267] = 1ULL; h_b.as_span()[534] = 100ULL; h_b.m_sign = 1;
    bigint h_res;
    BigIntCore::mul_toom3(h_res, h_a, h_b);
    TEST_ASSERT(h_res.size() > 1000U);

    // Toom-3 with b_len < 2*m and a_len < 2*m (a2/b2 empty) & a1/b1 empty
    bigint t_empty; t_empty.resize(66, 0ULL);
    t_empty.as_span()[0] = 5ULL; t_empty.m_sign = 1;
    bigint t_full{make_pattern_bigint(66, 333ULL)};
    BigIntCore::mul_toom3(q, t_empty, t_full);
    TEST_ASSERT(q == t_full * 5ULL);
    BigIntCore::mul_toom3(q, t_full, t_empty);
    TEST_ASSERT(q == t_full * 5ULL);

    // Bitwise: shift_left_limbs self-alias + shift_left limb_shift == 0, size 4 no overflow
    bigint sl4{make_pattern_bigint(4, 999ULL)};
    sl4.as_span()[3] &= ~(1ULL << 63U);
    sl4.as_span()[3] |= 1ULL;
    sl4 <<= 1;
    bigint sl2{make_pattern_bigint(2, 888ULL)};
    sl2.as_span()[1] &= ~(1ULL << 63U);
    sl2.as_span()[1] |= 1ULL;
    sl2 <<= 1;
    bigint sl1{5ULL};
    sl1 <<= 1;
    TEST_ASSERT(sl1 == 10);
    // shift_right self-alias limb_shift == 0, sizes 1/2/4 clearing top limb to 0
    bigint sr2; sr2.resize(2, 0ULL); sr2.as_span()[1] = 1ULL; sr2.m_sign = 1;
    sr2 >>= 1;
    TEST_ASSERT(sr2.size() == 1U);
    bigint sr4; sr4.resize(4, 0ULL); sr4.as_span()[3] = 1ULL; sr4.m_sign = 1;
    sr4 >>= 1;
    TEST_ASSERT(sr4.size() == 3U);
    bigint sr6; sr6.resize(6, 0ULL); sr6.as_span()[5] = 1ULL; sr6.m_sign = 1;
    sr6 >>= 1;
    TEST_ASSERT(sr6.size() == 5U);
    // shift_right_positive non-alias with bit_shift == 0 & bit_shift > 0 & limb_shift >= old_size
    BigIntCore::shift_right_positive(r, sr2, 64U);
    TEST_ASSERT(r.is_zero());
    // bitwise_not positive with k == a.m_size on small SBO
    bigint all_ff1{std::numeric_limits<std::uint64_t>::max()};
    BigIntCore::bitwise_not(r, all_ff1);
    TEST_ASSERT(r == -(all_ff1 + 1));
    // bitwise_and / or / xor with &res == &b and smaller capacity than a
    bigint wide_a{make_pattern_bigint(8, 222ULL)};
    bigint narrow_b{make_pattern_bigint(2, 333ULL)};
    BigIntCore::bitwise_or(narrow_b, wide_a, narrow_b);
    TEST_ASSERT(narrow_b.size() == 8U);
    narrow_b = make_pattern_bigint(2, 333ULL);
    BigIntCore::bitwise_xor(narrow_b, wide_a, narrow_b);
    TEST_ASSERT(narrow_b.size() == 8U);
    narrow_b = make_pattern_bigint(2, 333ULL);
    BigIntCore::bitwise_and(narrow_b, wide_a, narrow_b);
    // bitwise_and with a > 0, b < 0, a.m_size > not_b.m_size
    BigIntCore::bitwise_and(r, wide_a, bigint{-3});
    TEST_ASSERT(r.size() == 8U);

    // Block Karatsuba with rem >= 4 and rem == 0
    bigint bk_a{make_pattern_bigint(48, 123ULL)};
    bigint bk_b{make_pattern_bigint(16, 456ULL)};
    BigIntCore::mul_core(r, bk_a, bk_b);
    BigIntCore::mul_schoolbook(q, bk_a, bk_b);
    TEST_ASSERT(r == q);
    bigint bk_c{make_pattern_bigint(50, 789ULL)}; // rem == 2 < 4
    BigIntCore::mul_core(r, bk_c, bk_b);
    BigIntCore::mul_schoolbook(q, bk_c, bk_b);
    TEST_ASSERT(r == q);
    bigint bk_d{make_pattern_bigint(54, 789ULL)}; // rem == 6 >= 4
    BigIntCore::mul_core(r, bk_d, bk_b);
    BigIntCore::mul_schoolbook(q, bk_d, bk_b);
    TEST_ASSERT(r == q);
}

auto test_coverage_deep_edges() -> void {
    // 1. Division deep edges: mul_slice_helper empty, div_knuth_raw nullptr/empty permutations, odd BZ large scratch
    {
        auto& arena{BigIntCore::ScratchArena::instance()};
        const BigIntCore::ScratchArena::Scope sc{arena};
        auto out{arena.allocate(16U)};
        std::array<std::uint64_t, 2> non_empty{3ULL, 1ULL};
        BigIntCore::mul_slice_helper(out, std::span<const std::uint64_t>{}, non_empty, arena);
        BigIntCore::mul_slice_helper(out, non_empty, std::span<const std::uint64_t>{}, arena);
        TEST_ASSERT(out[0] == 0ULL && out[1] == 0ULL);

        std::array<std::uint64_t, 64> scratch{};
        std::array<std::uint64_t, 8> qb{}, rb{};
        std::array<std::uint64_t, 2> u2{10ULL, 1ULL}, u_cmp{5ULL, 1ULL}, v_cmp{6ULL, 1ULL};
        std::array<std::uint64_t, 3> v3{5ULL, 2ULL, 1ULL};
        BigIntCore::div_knuth_raw(qb, nullptr, std::span<std::uint64_t>{}, nullptr, u2, v3, scratch);
        BigIntCore::div_knuth_raw(qb, nullptr, std::span<std::uint64_t>{}, nullptr, u_cmp, v_cmp, scratch);
        BigIntCore::div_knuth_raw(std::span<std::uint64_t>{}, nullptr, rb, nullptr, u2, u2, scratch);
        BigIntCore::div_knuth_raw(qb, nullptr, rb, nullptr, std::span<const std::uint64_t>{}, v3, scratch);
        std::array<std::uint64_t, 1> d1{3ULL};
        BigIntCore::div_knuth_raw(qb, nullptr, rb, nullptr, u2, d1, scratch);
        BigIntCore::div_knuth_raw(std::span<std::uint64_t>{}, nullptr, rb, nullptr, u2, d1, scratch);
        std::array<std::uint64_t, 2> u_exact{9ULL, 0ULL};
        BigIntCore::div_knuth_raw(qb, nullptr, std::span<std::uint64_t>{}, nullptr, u_exact, d1, scratch);
        // u_exact with q_out non-empty and r_len non-null and rem == 0
        std::size_t rl{99};
        BigIntCore::div_knuth_raw(qb, nullptr, rb, &rl, u_exact, d1, scratch);
        TEST_ASSERT(rl == 0U);
        BigIntCore::div_knuth_raw(std::span<std::uint64_t>{}, nullptr, std::span<std::uint64_t>{}, &rl, u2, d1, scratch);
        TEST_ASSERT(rl == 1U);

        // Knuth D with u_mid = 0x7FFFFFFFFFFFFFFDULL triggers q_hat decrement inside u_hi == v_hi
        bigint v_hi_eq; v_hi_eq.resize(3, 0ULL);
        v_hi_eq.as_span()[2] = 0x8000000000000000ULL;
        v_hi_eq.as_span()[1] = 0xFFFFFFFFFFFFFFFFULL;
        v_hi_eq.as_span()[0] = 0ULL;
        v_hi_eq.m_sign = 1;
        bigint u_hi_eq; u_hi_eq.resize(4, 0ULL);
        u_hi_eq.as_span()[3] = 0x8000000000000000ULL;
        u_hi_eq.as_span()[2] = 0x7FFFFFFFFFFFFFFDULL;
        u_hi_eq.as_span()[1] = 0ULL;
        u_hi_eq.m_sign = 1;
        bigint q, r;
        BigIntCore::div_mod_core_knuth(&q, &r, u_hi_eq, v_hi_eq);
        TEST_ASSERT(q * v_hi_eq + r == u_hi_eq && r < v_hi_eq);

        // div_mod_core_knuth with q_out==nullptr, r_out==nullptr, and q_out==&u
        BigIntCore::div_mod_core_knuth(nullptr, nullptr, u_hi_eq, v_hi_eq);
        BigIntCore::div_mod_core_knuth(nullptr, nullptr, bigint{0}, v_hi_eq);
        BigIntCore::div_mod_core_knuth(nullptr, nullptr, v_hi_eq, u_hi_eq);
        BigIntCore::div_mod_core_knuth(nullptr, nullptr, v_hi_eq, v_hi_eq);
        bigint u_self{u_hi_eq};
        BigIntCore::div_mod_core_knuth(&u_self, nullptr, u_self, v_hi_eq);
        TEST_ASSERT(u_self == q);

        // div_mod_core with q_out==nullptr, r_out==nullptr for 0, <, ==, single-limb
        BigIntCore::div_mod_core(nullptr, nullptr, bigint{0}, v_hi_eq);
        BigIntCore::div_mod_core(nullptr, nullptr, v_hi_eq, u_hi_eq);
        BigIntCore::div_mod_core(nullptr, nullptr, v_hi_eq, v_hi_eq);
        BigIntCore::div_mod_core(nullptr, nullptr, bigint{13}, bigint{5});

        // bz_div2by1_raw with odd n >= 32 and total_scratch > 512 (triggers lines 853-856)
        bigint b_odd{make_pattern_bigint(201, 555ULL)};
        b_odd.as_span()[200] |= (1ULL << 63U);
        bigint a_odd{make_pattern_bigint(350, 666ULL)};
        auto oq{arena.allocate(202U)};
        auto or_buf{arena.allocate(202U)};
        std::size_t oql{0}, orl{0};
        BigIntCore::bz_div2by1_raw(oq, &oql, or_buf, &orl, a_odd.as_span(), b_odd.as_span(), 201U, arena);
        TEST_ASSERT(oql > 0U);
    }

    // 2. Arithmetic deep edges: add/sub heap->SBO shrink, BasicBigInt<2> reserve, exact carry to end
    {
        BasicBigInt<2> b2_dst{make_pattern_bigint(6, 12ULL)};
        bigint a1{1}, a2{bigint{1} << 64}, a3{bigint{1} << 128}, a4{bigint{1} << 192}, z{0};
        BigIntCore::add_unsigned_sbo4(b2_dst, a1, z);
        b2_dst.m_sign = 1;
        TEST_ASSERT(b2_dst == 1 && b2_dst.is_sbo());
        BasicBigInt<2> b2_sbo;
        BigIntCore::add_unsigned_sbo4(b2_sbo, a3, z);
        b2_sbo.m_sign = 1;
        TEST_ASSERT(b2_sbo.size() == 3U && !b2_sbo.is_sbo());
        BigIntCore::sub_unsigned_sbo4(b2_dst, a2, z);
        b2_dst.m_sign = 1;
        TEST_ASSERT(b2_dst.size() == 2U && b2_dst.is_sbo());
        BasicBigInt<2> b2_sbo2;
        BigIntCore::sub_unsigned_sbo4(b2_sbo2, a4, z);
        b2_sbo2.m_sign = 1;
        TEST_ASSERT(b2_sbo2.size() == 4U && !b2_sbo2.is_sbo());

        // add_unsigned_general where carry finishes exactly at max_len (i == max_len, carry == 0)
        bigint s_len; s_len.resize(6, 0xFFFFFFFFFFFFFFFFULL); s_len.m_sign = 1;
        bigint l_len; l_len.resize(10, 0xFFFFFFFFFFFFFFFFULL); l_len.as_span()[9] = 0x7FFFFFFFFFFFFFFFULL; l_len.m_sign = 1;
        bigint ta{s_len}; BigIntCore::add_unsigned_general(ta, ta, l_len); ta.m_sign = 1;
        bigint tb{s_len}; BigIntCore::add_unsigned_general(tb, l_len, tb); tb.m_sign = 1;
        bigint ref; BigIntCore::add_unsigned_general(ref, s_len, l_len); ref.m_sign = 1;
        TEST_ASSERT(ta == ref && tb == ref);
        bigint s_big; s_big.resize(130, 0xFFFFFFFFFFFFFFFFULL); s_big.m_sign = 1;
        bigint l_big; l_big.resize(140, 0xFFFFFFFFFFFFFFFFULL); l_big.as_span()[139] = 0x7FFFFFFFFFFFFFFFULL; l_big.m_sign = 1;
        bigint ta2{s_big}; BigIntCore::add_unsigned_general(ta2, ta2, l_big); ta2.m_sign = 1;
        bigint tb2{s_big}; BigIntCore::add_unsigned_general(tb2, l_big, tb2); tb2.m_sign = 1;
        bigint ref2; BigIntCore::add_unsigned_general(ref2, s_big, l_big); ref2.m_sign = 1;
        TEST_ASSERT(ta2 == ref2 && tb2 == ref2);

        // sub_magnitude_core alias shrinking to SBO (sz <= 4) and 0
        bigint big6; big6.resize(6, 0ULL); big6.as_span()[5] = 1ULL; big6.m_sign = 1;
        bigint sml5; sml5.resize(5, 0xFFFFFFFFFFFFFFFFULL); sml5.m_sign = 1;
        bigint sub_sbo{sml5};
        BigIntCore::sub_magnitude_core(sub_sbo, big6, sub_sbo);
        TEST_ASSERT(sub_sbo == 1 && sub_sbo.is_sbo());

        // add_signed / sub_signed with 1 operand <= 4 limbs and 1 operand > 4 limbs
        bigint small3{make_pattern_bigint(3, 19ULL)};
        bigint big6_p{make_pattern_bigint(6, 23ULL)};
        TEST_ASSERT((big6_p + (-small3)) - (-small3) == big6_p);
        TEST_ASSERT(((-small3) + big6_p) == big6_p - small3);
        TEST_ASSERT((big6_p - small3) + small3 == big6_p);
        TEST_ASSERT((small3 - big6_p) + big6_p == small3);
    }

    // 3. Bitwise deep edges: shift_left/right self-alias exact zeroing, bitwise_not alias/non-alias
    {
        // shift_left self-alias limb_shift > 0, bit_shift > 0, no overflow
        bigint s6{make_pattern_bigint(6, 31ULL)};
        s6.as_span()[5] &= ~(1ULL << 63U);
        s6.as_span()[5] |= 1ULL;
        bigint s6_ref{s6 << 65};
        s6 <<= 65;
        TEST_ASSERT(s6 == s6_ref);

        // shift_right self-alias sizes 1, 2, 4 yielding 0 and 1
        bigint sr1{1}; sr1 >>= 1; TEST_ASSERT(sr1.is_zero());
        bigint sr2{1}; sr2.resize(2, 0ULL); sr2.as_span()[0] = 0ULL; sr2.as_span()[1] = 1ULL; sr2 >>= 63;
        TEST_ASSERT(sr2 == 2);
        bigint sr4; sr4.resize(4, 0ULL); sr4.as_span()[3] = 1ULL; sr4.m_sign = 1; sr4 >>= 1;
        TEST_ASSERT(sr4.size() == 3U);
        bigint sr_big{make_pattern_bigint(6, 41ULL)};
        sr_big >>= 64; // limb_shift=1, bit_shift=0
        TEST_ASSERT(sr_big.size() == 5U);
        bigint sr_big2{make_pattern_bigint(6, 42ULL)};
        sr_big2.as_span()[5] = 1ULL;
        sr_big2 >>= 1; // top limb clears to 0
        TEST_ASSERT(sr_big2.size() == 5U);

        // bitwise_not: k == a.m_size (all ones) & negative single limb & negative multi-limb low zero
        bigint all1; all1.resize(2, 0xFFFFFFFFFFFFFFFFULL); all1.m_sign = 1;
        bigint r;
        BigIntCore::bitwise_not(r, all1);
        TEST_ASSERT(r == -(all1 + 1));
        bigint neg_lo0; neg_lo0.resize(3, 0ULL); neg_lo0.as_span()[2] = 5ULL; neg_lo0.m_sign = -1;
        BigIntCore::bitwise_not(r, neg_lo0);
        TEST_ASSERT(r == (-neg_lo0) - 1);
        BigIntCore::bitwise_not(neg_lo0, neg_lo0);
        TEST_ASSERT(neg_lo0 == r);

        // bitwise_and / or / xor self-alias clearing to zero for sizes 1, 2, 4
        bigint b1a{1}, b1b{2};
        BigIntCore::bitwise_and(b1a, b1a, b1b); TEST_ASSERT(b1a.is_zero());
        bigint b2a; b2a.resize(2, 0ULL); b2a.as_span()[0] = 1ULL; b2a.as_span()[1] = 2ULL; b2a.m_sign = 1;
        bigint b2b; b2b.resize(2, 0ULL); b2b.as_span()[0] = 4ULL; b2b.as_span()[1] = 8ULL; b2b.m_sign = 1;
        BigIntCore::bitwise_and(b2a, b2a, b2b); TEST_ASSERT(b2a.is_zero());
        bigint b4a; b4a.resize(4, 0ULL); b4a.as_span()[0] = 1ULL; b4a.as_span()[3] = 2ULL; b4a.m_sign = 1;
        bigint b4b; b4b.resize(4, 0ULL); b4b.as_span()[0] = 4ULL; b4b.as_span()[3] = 8ULL; b4b.m_sign = 1;
        BigIntCore::bitwise_and(b4a, b4a, b4b); TEST_ASSERT(b4a.is_zero());
        bigint b4x{b4b};
        BigIntCore::bitwise_xor(b4x, b4x, b4b); TEST_ASSERT(b4x.is_zero());
        bigint b2x{b2b};
        BigIntCore::bitwise_xor(b2x, b2x, b2b); TEST_ASSERT(b2x.is_zero());
        bigint b1x{5};
        BigIntCore::bitwise_xor(b1x, b1x, bigint{5}); TEST_ASSERT(b1x.is_zero());
        // bitwise_or with &res == &a, equal size 1/2/4, and unequal size where a < b
        bigint o1{3}; BigIntCore::bitwise_or(o1, o1, bigint{5}); TEST_ASSERT(o1 == 7);
        bigint o2; o2.resize(2, 1ULL); o2.m_sign = 1;
        BigIntCore::bitwise_or(o2, o2, o2); TEST_ASSERT(o2.size() == 2U);
        bigint o4; o4.resize(4, 1ULL); o4.m_sign = 1;
        BigIntCore::bitwise_or(o4, o4, o4); TEST_ASSERT(o4.size() == 4U);
        // BasicBigInt<4> &=, |=, ^= clearing to zero
        bigint c1{1}; c1 &= bigint{2}; TEST_ASSERT(c1.is_zero());
        bigint c2; c2.resize(2, 0ULL); c2.as_span()[1] = 1ULL; c2.m_sign = 1;
        bigint c2m; c2m.resize(2, 0ULL); c2m.as_span()[0] = 1ULL; c2m.m_sign = 1;
        c2 &= c2m; TEST_ASSERT(c2.is_zero());
        bigint c4; c4.resize(4, 0ULL); c4.as_span()[3] = 1ULL; c4.m_sign = 1;
        bigint c4m; c4m.resize(4, 0ULL); c4m.as_span()[0] = 1ULL; c4m.m_sign = 1;
        c4 &= c4m; TEST_ASSERT(c4.is_zero());
        bigint c9; c9.resize(9, 0ULL); c9.as_span()[8] = 1ULL; c9.m_sign = 1;
        bigint c9m; c9m.resize(9, 0ULL); c9m.as_span()[0] = 1ULL; c9m.m_sign = 1;
        c9 &= c9m; TEST_ASSERT(c9.is_zero());
        bigint cx1{5}; cx1 ^= bigint{5}; TEST_ASSERT(cx1.is_zero());
        bigint cx2; cx2.resize(2, 7ULL); cx2.m_sign = 1; cx2 ^= cx2; TEST_ASSERT(cx2.is_zero());
        bigint cx4; cx4.resize(4, 7ULL); cx4.m_sign = 1; cx4 ^= cx4; TEST_ASSERT(cx4.is_zero());
        bigint cx9; cx9.resize(9, 7ULL); cx9.m_sign = 1; cx9 ^= cx9; TEST_ASSERT(cx9.is_zero());
        // operator|= when a is 1, 2, 4, 9 limbs and >= b
        bigint or9{make_pattern_bigint(9, 55ULL)};
        or9 |= bigint{1};
        or9 |= ((bigint{1} << 64) + 1);
        or9 |= ((bigint{1} << 192) + 1);
        or9 |= make_pattern_bigint(6, 56ULL);
        TEST_ASSERT(or9.size() == 9U);
    }

    // 4. Multiplication deep edges: Karatsuba zero parts & s_p=+1, Toom-3 s_a=-1/s_b=-1, block karatsuba rem==0
    {
        bigint k_hi; k_hi.resize(20, 0ULL); k_hi.as_span()[19] = 7ULL; k_hi.m_sign = 1;
        bigint k_lo; k_lo.resize(16, 0ULL); k_lo.as_span()[0] = 5ULL; k_lo.m_sign = 1;
        bigint r, ref;
        BigIntCore::mul_karatsuba(r, k_hi, k_lo);
        BigIntCore::mul_schoolbook(ref, k_hi, k_lo);
        TEST_ASSERT(r == ref);
        BigIntCore::mul_karatsuba(r, k_hi, k_hi);
        BigIntCore::mul_schoolbook(ref, k_hi, k_hi);
        TEST_ASSERT(r == ref);
        // s_a = -1, s_b = -1 -> s_p = +1
        bigint k_neg1; k_neg1.resize(20, 0ULL); k_neg1.as_span()[0] = 1ULL; k_neg1.as_span()[10] = 9ULL; k_neg1.m_sign = 1;
        BigIntCore::mul_karatsuba(r, k_neg1, k_neg1);
        BigIntCore::mul_schoolbook(ref, k_neg1, k_neg1);
        TEST_ASSERT(r == ref);
        // mul_karatsuba with large operand (> 128 limbs -> ScratchArena path)
        bigint k150{make_pattern_bigint(150, 17ULL)};
        BigIntCore::mul_karatsuba(r, k150, k150);
        BigIntCore::mul_toom3(ref, k150, k150);
        TEST_ASSERT(r == ref);
        // mul_core with unbalanced b.size() >= 2*a.size() and &res == &b
        bigint s16{make_pattern_bigint(16, 21ULL)};
        bigint l40{make_pattern_bigint(40, 22ULL)};
        bigint l40_self{l40};
        BigIntCore::mul_core(l40_self, s16, l40_self);
        BigIntCore::mul_schoolbook(ref, s16, l40);
        TEST_ASSERT(l40_self == ref);
        // mul_single_limb without carry
        bigint sl_nc{make_pattern_bigint(5, 31ULL)};
        sl_nc.as_span()[4] = 1ULL;
        BigIntCore::mul_single_limb(r, sl_nc, 2ULL, 1);
        TEST_ASSERT(r.size() == 5U);
    }

    // 5. BigInt facade extras: int32/uint32, !, const storage, binary/bitset, constant proxy
    {
        const bigint p{42};
        const bigint z{0};
        TEST_ASSERT(static_cast<std::int32_t>(p) == 42);
        TEST_ASSERT(static_cast<std::uint32_t>(p) == 42U);
        TEST_ASSERT(!z && !(!p));
        TEST_ASSERT(p.storage().size() == 1U);
        bigint mut{p};
        TEST_ASSERT(mut.storage().size() == 1U);
        TEST_ASSERT(bigint::try_from_binary_string("0b1010").value() == 10);
        TEST_ASSERT(bigint::try_from_binary_string("111").value() == 7);
        TEST_ASSERT((-(bigint{1} << 70)).to_binary_string().front() == '-');
        TEST_ASSERT(numeric::to_bitset<65>(bigint{-1}).all());
        TEST_ASSERT(numeric::to_bitset<65>(bigint{-(bigint{1} << 64)}).test(64));
        TEST_ASSERT(numeric::to_bitset<65>(bigint{5}).test(0));
        TEST_ASSERT(bigint{1} == 1 && 1 == bigint{1} && bigint{1} != 2 && 2 != bigint{1});
        // Direct BigIntBase default/copy/move edge cases
        TEST_ASSERT(p[0] == 42ULL);
        TEST_ASSERT(mut[0] == 42ULL);
        TEST_ASSERT(bigint{10}.try_from_string("000").value() == 0);
        // BasicBigInt<2> *= with 1-limb rhs forcing reserve
        BasicBigInt<2> b2m{make_pattern_bigint(2, 91ULL)};
        b2m.as_span()[1] = 0xFFFFFFFFFFFFFFFFULL;
        b2m *= BasicBigInt<2>{2};
        TEST_ASSERT(b2m.size() == 3U);
        // BasicBigInt<4> -= / += with integral types
        bigint ci{10};
        ci += 5; ci -= 3; ci *= 2; ci /= 4; ci %= 4;
        ci &= 7; ci |= 8; ci ^= 1;
        TEST_ASSERT(ci == 11);
        TEST_ASSERT(static_cast<bool>(bigint::one) && !static_cast<bool>(bigint::zero));
        TEST_ASSERT(static_cast<std::int64_t>(bigint::one) == 1);
        TEST_ASSERT(bigint::one() == 1 && bigint::zero() == 0);
        TEST_ASSERT(bigint::zero == 0 && 0 == bigint::zero);
        TEST_ASSERT(bigint::one != 0 && 0 != bigint::one);
        TEST_ASSERT(bigint::zero == bigint::zero && bigint::zero != bigint::one);
        // StringConversion: negative 1-limb with 20 digits (UINT64_MAX)
        const bigint umax_neg{-bigint{std::numeric_limits<std::uint64_t>::max()}};
        TEST_ASSERT(umax_neg.to_string() == "-18446744073709551615");
    }
}

auto test_coverage_final_push() -> void {
    bigint q, r;

    // 1. Division: bz_div3by2 / bz_div2by1 with q == 0 and r == 0; div_mod_core_knuth r_out == &u
    {
        bigint b32{make_pattern_bigint(32, 303ULL)};
        b32.as_span()[31] |= (1ULL << 63U);
        bigint small10{make_pattern_bigint(10, 12ULL)};
        BigIntCore::bz_div3by2(&q, &r, b32, b32, 16U);
        TEST_ASSERT(q == 1 && r.is_zero());
        BigIntCore::bz_div3by2(&q, &r, small10, b32, 16U);
        TEST_ASSERT(q.is_zero() && r == small10);
        BigIntCore::bz_div2by1(&q, &r, b32, b32);
        TEST_ASSERT(q == 1 && r.is_zero());
        BigIntCore::bz_div2by1(&q, &r, small10, b32);
        TEST_ASSERT(q.is_zero() && r == small10);

        // Knuth D: r_out == &u, and q_hat adjust on p_hi == r_hat && p_lo > u_lo
        bigint v_eq; v_eq.resize(3, 0ULL);
        v_eq.as_span()[2] = 0x8000000000000000ULL;
        v_eq.as_span()[1] = 0xFFFFFFFFFFFFFFFFULL;
        v_eq.as_span()[0] = 0ULL;
        v_eq.m_sign = 1;
        bigint u_eq; u_eq.resize(4, 0ULL);
        u_eq.as_span()[3] = 0x8000000000000000ULL;
        u_eq.as_span()[2] = 0x7FFFFFFFFFFFFFFEULL; // r_hat = 2^64-2 == p_hi, p_lo = 1 > u_lo = 0!
        u_eq.as_span()[1] = 0ULL;
        u_eq.m_sign = 1;
        BigIntCore::div_mod_core_knuth(&q, &r, u_eq, v_eq);
        TEST_ASSERT(q * v_eq + r == u_eq && r < v_eq);
        bigint u_rem{u_eq};
        BigIntCore::div_mod_core_knuth(nullptr, &u_rem, u_rem, v_eq);
        TEST_ASSERT(u_rem == r);

        // Knuth D else branch (u_hi != v_hi) triggering p_hi == r_hat && p_lo > u_lo AND add-back
        bigint v_ab; v_ab.resize(3, 0ULL);
        v_ab.as_span()[2] = 0x8000000000000000ULL;
        v_ab.as_span()[1] = 0xFFFFFFFFFFFFFFFFULL;
        v_ab.as_span()[0] = 0xFFFFFFFFFFFFFFFFULL;
        v_ab.m_sign = 1;
        bigint u_ab; u_ab.resize(4, 0ULL);
        u_ab.as_span()[3] = 0x7FFFFFFFFFFFFFFFULL;
        u_ab.as_span()[2] = 0xFFFFFFFFFFFFFFFEULL;
        u_ab.as_span()[1] = 0ULL;
        u_ab.as_span()[0] = 0ULL;
        u_ab.m_sign = 1;
        BigIntCore::div_mod_core_knuth(&q, &r, u_ab, v_ab);
        TEST_ASSERT(q * v_ab + r == u_ab && r < v_ab);

        // Knuth D add-back b > 0 case
        bigint v_back; v_back.resize(3, 0ULL);
        v_back.as_span()[2] = 0x8000000000000000ULL;
        v_back.as_span()[1] = 0ULL;
        v_back.as_span()[0] = 0xFFFFFFFFFFFFFFFFULL;
        v_back.m_sign = 1;
        bigint u_back; u_back.resize(4, 0ULL);
        u_back.as_span()[3] = 0x4000000000000000ULL;
        u_back.as_span()[2] = 0ULL;
        u_back.as_span()[1] = 0ULL;
        u_back.as_span()[0] = 0ULL;
        u_back.m_sign = 1;
        BigIntCore::div_mod_core_knuth(&q, &r, u_back, v_back);
        TEST_ASSERT(q * v_back + r == u_back && r < v_back);

        // div_mod_core Burnikel-Ziegler with u_shifted having multiple blocks & r_cur_len == 0
        bigint b32_norm{make_pattern_bigint(32, 71ULL)};
        b32_norm.as_span()[31] |= (1ULL << 63U);
        bigint a_exact_blk;
        a_exact_blk.resize(128, 0ULL);
        a_exact_blk.as_span()[96] = 1ULL;
        a_exact_blk.m_sign = 1;
        a_exact_blk.normalize();
        BigIntCore::div_qr(q, r, a_exact_blk, b32_norm);
        TEST_ASSERT(q * b32_norm + r == a_exact_blk && r < b32_norm);
        BigIntCore::div_mod_core(nullptr, nullptr, a_exact_blk, b32_norm);
        // BZ with q_step == 0 in a middle block (a = b * (beta^64 + 1))
        bigint factor; factor.resize(65, 0ULL); factor.as_span()[64] = 1ULL; factor.as_span()[0] = 1ULL; factor.m_sign = 1;
        bigint prod_gap{b32_norm * factor};
        BigIntCore::div_qr(q, r, prod_gap, b32_norm);
        TEST_ASSERT(q == factor && r.is_zero());

        // bz_div3by2_raw with b0 empty (lower half of b is all zeros)
        bigint b32_b0_zero;
        b32_b0_zero.resize(32, 0ULL);
        for (std::size_t i{16}; i < 32U; ++i) {
            b32_b0_zero.as_span()[i] = b32_norm.as_span()[i];
        }
        b32_b0_zero.m_sign = 1;
        bigint a48{make_pattern_bigint(48, 81ULL)};
        auto& arena{BigIntCore::ScratchArena::instance()};
        const BigIntCore::ScratchArena::Scope sc{arena};
        auto bzq{arena.allocate(33U)};
        auto bzr{arena.allocate(66U)};
        std::size_t bql{0}, brl{0};
        BigIntCore::bz_div3by2_raw(bzq, &bql, bzr, &brl, a48.as_span(), b32_b0_zero.as_span(), 16U, arena);
        BigIntCore::bz_div2by1_raw(bzq, &bql, bzr, &brl, b32_norm.as_span().subspan(0, 8), b32_norm.as_span(), 32U, arena);
        // bz_div3by2_raw with a_hi_len == 2*k and high half < b1
        bigint a48_lt; a48_lt.resize(48, 0ULL);
        a48_lt.as_span()[47] = b32_norm.as_span()[31] - 1ULL;
        a48_lt.m_sign = 1;
        BigIntCore::bz_div3by2_raw(bzq, &bql, bzr, &brl, a48_lt.as_span(), b32_norm.as_span(), 16U, arena);
        // bz_div3by2_raw with a_hi_len == 2*k and high half > b1
        bigint a48_gt; a48_gt.resize(48, 0ULL);
        for (std::size_t i{0}; i < 16U; ++i) {
            a48_gt.as_span()[32U + i] = b32_norm.as_span()[16U + i];
        }
        a48_gt.as_span()[47] |= 1ULL;
        if (a48_gt.as_span()[47] == b32_norm.as_span()[31]) {
            a48_gt.as_span()[32] = b32_norm.as_span()[16] + 1ULL;
        }
        a48_gt.m_sign = 1;
        BigIntCore::bz_div3by2_raw(bzq, &bql, bzr, &brl, a48_gt.as_span(), b32_norm.as_span(), 16U, arena);
        // Force bz_div2by1 with r == nullptr, q != nullptr
        BigIntCore::bz_div2by1(&q, nullptr, a48, b32_norm);
        BigIntCore::bz_div3by2(&q, nullptr, a48, b32_norm, 16U);

        // BZ with sigma > 0 and r_cur_len > limb_s and r_cur_len <= limb_s
        bigint b33{make_pattern_bigint(33, 91ULL)};
        b33.as_span()[32] = 0x0000000100000000ULL;
        bigint a100{b33 * make_pattern_bigint(40, 92ULL) + bigint{12345}};
        BigIntCore::div_qr(q, r, a100, b33);
        TEST_ASSERT(r == 12345);
        bigint a100_eq{b33 * make_pattern_bigint(40, 92ULL)};
        BigIntCore::div_qr(q, r, a100_eq, b33);
        TEST_ASSERT(r.is_zero());
    }

    // 2. Multiplication: add_limbs_raw a < b, mul_karatsuba_raw b_len <= m, mul_block_karatsuba_raw b_len < 16,
    //    mul_dispatch_raw empty b & b_len >= 2*a_len, mul_toom3_raw b_len < m, mul_karatsuba/mul_toom3 empty
    {
        std::array<std::uint64_t, 6> mdst{};
        std::array<std::uint64_t, 1> ma{5ULL};
        std::array<std::uint64_t, 3> mb{1ULL, 2ULL, 3ULL};
        TEST_ASSERT(BigIntCore::add_limbs_raw(mdst, ma, mb) == 3U);

        auto& arena{BigIntCore::ScratchArena::instance()};
        const BigIntCore::ScratchArena::Scope sc{arena};
        auto scratch{arena.allocate(8192U)};
        auto mout{arena.allocate(200U)};
        bigint a34{make_pattern_bigint(34, 13ULL)};
        bigint b16{make_pattern_bigint(16, 14ULL)};
        BigIntCore::mul_karatsuba_raw(mout, a34.as_span(), b16.as_span(), scratch);
        BigIntCore::mul_karatsuba_raw(mout, b16.as_span(), a34.as_span(), scratch);
        BigIntCore::mul_block_karatsuba_raw(mout, a34.as_span(), make_pattern_bigint(10, 15ULL).as_span(), scratch);
        BigIntCore::mul_dispatch_raw(mout, a34.as_span(), std::span<const std::uint64_t>{}, scratch);
        BigIntCore::mul_dispatch_raw(mout, b16.as_span(), a34.as_span(), scratch);
        BigIntCore::mul_toom3_raw(mout, make_pattern_bigint(72, 16ULL).as_span(), b16.as_span(), scratch);
        BigIntCore::mul_toom3_raw(mout, b16.as_span(), make_pattern_bigint(72, 16ULL).as_span(), scratch);

        bigint z{0};
        BigIntCore::mul_karatsuba(q, z, a34);
        BigIntCore::mul_karatsuba(q, a34, z);
        BigIntCore::mul_toom3(q, z, a34);
        BigIntCore::mul_toom3(q, a34, z);
        BigIntCore::mul_core(q, make_pattern_bigint(16, 17ULL), make_pattern_bigint(40, 18ULL));
        BigIntCore::mul_core(q, make_pattern_bigint(40, 18ULL), make_pattern_bigint(16, 17ULL));
        TEST_ASSERT(q.size() > 0U);

        // ScratchArena chunk reuse where cur_chunk.size >= count
        auto& arena2{BigIntCore::ScratchArena::instance()};
        {
            const BigIntCore::ScratchArena::Scope s1{arena2};
            (void)arena2.allocate(70000U);
            (void)arena2.allocate(70000U);
        }
        {
            const BigIntCore::ScratchArena::Scope s2{arena2};
            (void)arena2.allocate(70000U); // consumes chunk 0
            auto sp_reuse{arena2.allocate(100U)}; // lands on existing chunk 1 with cur_chunk.size >= count!
            TEST_ASSERT(sp_reuse.size() == 100U);
        }
    }

    // 3. Arithmetic: SBO=2/4 add/sub sizes & self-alias sub shrinking to 0
    {
        bigint a{make_pattern_bigint(3, 51ULL)};
        bigint b{make_pattern_bigint(3, 52ULL)};
        bigint c;
        BigIntCore::add_unsigned_sbo4(c, a, b);
        c.m_sign = 1;
        TEST_ASSERT(c.size() >= 3U);

        bigint p_hi; p_hi.resize(135, 0ULL); p_hi.as_span()[134] = 1ULL; p_hi.m_sign = 1;
        bigint p_lo; p_lo.resize(134, 0xFFFFFFFFFFFFFFFFULL); p_lo.m_sign = 1;
        bigint p_alias{p_lo};
        BigIntCore::sub_magnitude_core(p_alias, p_hi, p_alias);
        TEST_ASSERT(p_alias == 1 && p_alias.is_sbo());

        // Non-alias sub_magnitude_core where borrow propagates to end
        bigint p_out;
        BigIntCore::sub_magnitude_core(p_out, p_hi, p_lo);
        p_out.m_sign = 1;
        TEST_ASSERT(p_out == 1 && p_out.is_sbo());
    }

    // 4. Bitwise: non-alias shifts & self-alias shift_right/left edge cases
    {
        bigint p4{make_pattern_bigint(4, 61ULL)};
        bigint out;
        BigIntCore::shift_left(out, p4, 3U);   // limb_shift == 0, bit_shift > 0
        BigIntCore::shift_left(out, p4, 64U);  // limb_shift > 0, bit_shift == 0
        BigIntCore::shift_left(out, p4, 67U);  // limb_shift > 0, bit_shift > 0
        BigIntCore::shift_right_positive(out, p4, 3U);  // limb_shift == 0, bit_shift > 0
        BigIntCore::shift_right_positive(out, p4, 64U); // limb_shift > 0, bit_shift == 0
        BigIntCore::shift_right_positive(out, p4, 67U); // limb_shift > 0, bit_shift > 0
        TEST_ASSERT(out.size() >= 2U);

        // shift_right self-alias size 4 -> size 3 (top limb becomes 0) & size 2 -> size 1
        bigint s4; s4.resize(4, 0ULL); s4.as_span()[3] = 1ULL; s4.m_sign = 1;
        BigIntCore::shift_right_positive(s4, s4, 1U);
        TEST_ASSERT(s4.size() == 3U);
        bigint s2; s2.resize(2, 0ULL); s2.as_span()[1] = 1ULL; s2.m_sign = 1;
        BigIntCore::shift_right_positive(s2, s2, 1U);
        TEST_ASSERT(s2.size() == 1U);
        // shift_right self-alias size 6 with limb_shift == 0, bit_shift == 1, top limb non-zero after shift
        bigint s6{make_pattern_bigint(6, 62ULL)};
        s6.as_span()[5] |= (1ULL << 63U);
        BigIntCore::shift_right_positive(s6, s6, 1U);
        TEST_ASSERT(s6.size() == 6U);
    }

    // 5. StringConversion: try_from_string char < '0' and > '9'; format_unpadded_dc huge k decrement
    {
        TEST_ASSERT(bigint::try_from_string("!").error() == BigIntError::InvalidFormat);
        TEST_ASSERT(bigint::try_from_string("~").error() == BigIntError::InvalidFormat);
        expect_throws([]() { (void)bigint::from_string("!"); }, "from_string !");
        expect_throws([]() { (void)bigint::from_string("~"); }, "from_string ~");
        TEST_ASSERT(bigint::try_from_binary_string("0101").value() == 5);
        TEST_ASSERT(bigint::try_from_binary_string("0b").error() == BigIntError::InvalidFormat);
        TEST_ASSERT(bigint::try_from_binary_string("0x").error() == BigIntError::InvalidFormat);
        // 19-digit max in to_string and 20-digit UINT64_MAX in 1-limb
        TEST_ASSERT(bigint{9999999999999999999ULL}.to_string() == "9999999999999999999");
        TEST_ASSERT(bigint{18446744073709551615ULL}.to_string() == "18446744073709551615");
    }

    // 6. Extra branch-closure cases for BigInt, Arithmetic, Bitwise, Multiplication, Storage, Division
    {
        // BigInt logical operators (all 4 truth-table combos)
        const bigint z{0}, p{1};
        TEST_ASSERT((p && 1) && !(p && 0) && !(z && 1) && !(z && 0));
        TEST_ASSERT((1 && p) && !(0 && p) && !(1 && z) && !(0 && z));
        TEST_ASSERT((p || 1) && (p || 0) && (z || 1) && !(z || 0));
        TEST_ASSERT((1 || p) && (0 || p) && (1 || z) && !(0 || z));

        // BigInt operator&= / ^= / |= on 2-limb clearing top limb while keeping low limb non-zero
        bigint m2a; m2a.resize(2, 0ULL); m2a.as_span()[0] = 7ULL; m2a.as_span()[1] = 1ULL; m2a.m_sign = 1;
        bigint m2b; m2b.resize(2, 0ULL); m2b.as_span()[0] = 7ULL; m2b.as_span()[1] = 2ULL; m2b.m_sign = 1;
        bigint t{m2a}; t &= m2b; TEST_ASSERT(t.size() == 1U && t[0] == 7ULL);
        bigint m2c; m2c.resize(2, 0ULL); m2c.as_span()[0] = 3ULL; m2c.as_span()[1] = 1ULL; m2c.m_sign = 1;
        t = m2a; t ^= m2c; TEST_ASSERT(t.size() == 1U && t[0] == 4ULL);
        t = m2a; t &= m2a; TEST_ASSERT(t == m2a);
        // BasicBigInt<2> /= and %= with 2-limb rhs and negative
        BasicBigInt<2> d2a{make_pattern_bigint(2, 77ULL)}, d2b{make_pattern_bigint(2, 78ULL)};
        d2a /= d2b;
        d2a = -make_pattern_bigint(3, 79ULL);
        d2a %= d2b;
        // BasicBigInt<1> *= triggering capacity growth inside *=(rhs) with 2-limb rhs
        BasicBigInt<1> g1; g1.resize(2, 0ULL); g1.as_span()[0] = 1ULL; g1.as_span()[1] = 1ULL; g1.m_sign = 1;
        g1 /= BasicBigInt<1>{1};
        g1 %= BasicBigInt<1>{1};
        TEST_ASSERT(g1.is_zero());

        // Arithmetic: add_unsigned_sbo4 with b.size() == 4 & res.capacity() >= 5; sub_unsigned_sbo4 with a.size() == 0 & b.size() == 4
        bigint a4{make_pattern_bigint(4, 11ULL)}, b4{make_pattern_bigint(4, 12ULL)};
        a4.as_span()[3] = 0xFFFFFFFFFFFFFFFFULL;
        b4.as_span()[3] = 0xFFFFFFFFFFFFFFFFULL;
        bigint r5; r5.reserve(8U);
        BigIntCore::add_unsigned_sbo4(r5, a4, b4);
        r5.m_sign = 1;
        TEST_ASSERT(r5.size() == 5U);
        bigint r0;
        BigIntCore::sub_unsigned_sbo4(r0, z, z);
        TEST_ASSERT(r0.is_zero());
        bigint b3{make_pattern_bigint(3, 13ULL)};
        BigIntCore::sub_unsigned_sbo4(r0, a4, b3);
        BigIntCore::sub_unsigned_sbo4(r0, a4, b4);

        // sub_magnitude_core self-alias (&res == &b) with a == b -> sz == 0 (<=128 and >128 limbs)
        bigint eq6{make_pattern_bigint(6, 21ULL)};
        bigint eq6_b{eq6};
        BigIntCore::sub_magnitude_core(eq6_b, eq6, eq6_b);
        TEST_ASSERT(eq6_b.is_zero() && eq6_b.is_sbo());
        bigint eq140{make_pattern_bigint(140, 22ULL)};
        bigint eq140_b{eq140};
        BigIntCore::sub_magnitude_core(eq140_b, eq140, eq140_b);
        TEST_ASSERT(eq140_b.is_zero() && eq140_b.is_sbo());
        // sub_magnitude_core non-alias with a.size() == b.size() == 6 and borrowing across limbs
        bigint nb_a{make_pattern_bigint(6, 23ULL)}, nb_b{make_pattern_bigint(6, 24ULL)};
        if (BigIntCore::compare_unsigned(nb_a.as_span(), nb_b.as_span()) < 0) {
            std::swap(nb_a, nb_b);
        }
        bigint nb_res;
        BigIntCore::sub_magnitude_core(nb_res, nb_a, nb_b);
        // add_unsigned_general with &res == &a && a_len >= b_len
        bigint ag_a{make_pattern_bigint(8, 25ULL)}, ag_b{make_pattern_bigint(5, 26ULL)};
        BigIntCore::add_unsigned_general(ag_a, ag_a, ag_b);
        ag_a.m_sign = 1;
        TEST_ASSERT(ag_a.size() >= 8U);

        // Bitwise: shift_right_positive self-alias size 2 & 4 with v1 != 0, top == 0, d[0] != 0
        bigint bs2; bs2.resize(2, 0ULL); bs2.as_span()[1] = 1ULL; bs2.m_sign = 1;
        bs2 >>= 63; TEST_ASSERT(bs2 == 2);
        bigint bs4; bs4.resize(4, 0ULL); bs4.as_span()[3] = 1ULL; bs4.m_sign = 1;
        bs4 >>= 1; TEST_ASSERT(bs4.size() == 3U);
        // shift_right_positive non-alias with bit_shift == 0 and limb_shift == 1 -> size > 4
        bigint br6;
        BigIntCore::shift_right_positive(br6, make_pattern_bigint(6, 33ULL), 64U);
        TEST_ASSERT(br6.size() == 5U);
        // bitwise_not positive 1-limb with k == 0
        bigint bn1{5};
        BigIntCore::bitwise_not(bn1, bn1);
        TEST_ASSERT(bn1 == -6);
        // bitwise_and / or / xor with &res == &b and a_len <= b_len (no reserve needed)
        bigint wa{make_pattern_bigint(3, 34ULL)}, wb{make_pattern_bigint(6, 35ULL)};
        bigint wb_copy{wb};
        BigIntCore::bitwise_or(wb_copy, wa, wb_copy);
        wb_copy = wb;
        BigIntCore::bitwise_xor(wb_copy, wa, wb_copy);
        wb_copy = wb;
        BigIntCore::bitwise_and(wb_copy, wa, wb_copy);
        TEST_ASSERT(wb_copy.size() <= 3U);

        // Storage: BasicBigInt<4> move_from heap->SBO when m_size <= m_sbo_capacity
        BigIntBase heap_only;
        heap_only.reserve(4U);
        heap_only[0] = 77ULL;
        heap_only.m_size = 1U;
        heap_only.m_sign = 1;
        BasicBigInt<4> target_sbo;
        target_sbo.move_from(std::move(heap_only));
        TEST_ASSERT(target_sbo == 77 && target_sbo.is_sbo());

        // Storage: assign_from into BasicBigInt<4> with heap buffer where src_size <= m_sbo_capacity and m_capacity < src_size is impossible,
        // test reserve no-op & assign_from self & shrink_to_sbo_if_possible when m_size > m_sbo_capacity
        BasicBigInt<2> stay_heap{make_pattern_bigint(6, 44ULL)};
        stay_heap.shrink_to_sbo_if_possible();
        TEST_ASSERT(!stay_heap.is_sbo() && stay_heap.size() == 6U);

        // Toom-3: a_len == 66, b_len == 66 with a0,a1,a2,b0,b1,b2 zero vs non-zero and s_a = -1, s_b = +1
        bigint tc1; tc1.resize(66, 0ULL); tc1.as_span()[22] = 100ULL; tc1.m_sign = 1; // a0==0, a2==0, s_a=-1
        bigint tc2; tc2.resize(66, 0ULL); tc2.as_span()[0] = 100ULL; tc2.m_sign = 1;  // b1==0, b2==0, s_b=+1
        bigint tc_r, tc_ref;
        BigIntCore::mul_toom3(tc_r, tc1, tc2);
        BigIntCore::mul_schoolbook(tc_ref, tc1, tc2);
        TEST_ASSERT(tc_r == tc_ref);
        BigIntCore::mul_toom3(tc_r, tc1, tc1);
        BigIntCore::mul_schoolbook(tc_ref, tc1, tc1);
        TEST_ASSERT(tc_r == tc_ref);
        // mul_karatsuba_raw with s_a = +1, s_b = +1, and zero a0
        bigint ka0_zero; ka0_zero.resize(20, 0ULL); ka0_zero.as_span()[19] = 9ULL; ka0_zero.m_sign = 1;
        bigint kb_full{make_pattern_bigint(20, 88ULL)};
        BigIntCore::mul_karatsuba(tc_r, ka0_zero, kb_full);
        BigIntCore::mul_schoolbook(tc_ref, ka0_zero, kb_full);
        TEST_ASSERT(tc_r == tc_ref);
        // mul_dispatch_raw with unbalanced sizes in Karatsuba/Toom3 range
        auto& arena{BigIntCore::ScratchArena::instance()};
        const BigIntCore::ScratchArena::Scope sc{arena};
        auto msc{arena.allocate(16384U)};
        auto mo{arena.allocate(400U)};
        BigIntCore::mul_block_karatsuba_raw(mo, make_pattern_bigint(64, 91ULL).as_span(),
                                            make_pattern_bigint(16, 92ULL).as_span(), msc);
        BigIntCore::mul_toom3_raw(mo, make_pattern_bigint(66, 93ULL).as_span(),
                                  make_pattern_bigint(66, 94ULL).as_span(), msc);
        // StringConversion: negative 20-digit, and 1-limb 18/19 digit boundary
        TEST_ASSERT(bigint{1000000000000000000ULL}.to_string().size() == 19U);
        TEST_ASSERT(bigint{999999999999999999ULL}.to_string().size() == 18U);
        TEST_ASSERT(bigint::from_string("00000000000000000000000001234567890123456789012345") > 0);
        // Division: div_mod_core single limb with r_out == nullptr
        bigint dq;
        BigIntCore::div_q(dq, make_pattern_bigint(5, 77ULL), bigint{7});
        TEST_ASSERT(dq.size() >= 4U);
        // Division: div_knuth_raw with u_len < v_len, q_len == nullptr, r_len == nullptr
        std::array<std::uint64_t, 64> dsc{};
        std::array<std::uint64_t, 4> dqb{}, drb{};
        std::array<std::uint64_t, 1> du{5ULL};
        std::array<std::uint64_t, 2> dv{1ULL, 1ULL};
        BigIntCore::div_knuth_raw(dqb, nullptr, drb, nullptr, du, dv, dsc);
        // BigInt: std::format("{:}") already covered; also test non-throwing try_isqrt with odd bitlen
        TEST_ASSERT(*numeric::try_isqrt(bigint{15}) == 3);
        TEST_ASSERT(*numeric::try_isqrt(bigint{16}) == 4);
        TEST_ASSERT(*numeric::try_isqrt(bigint{17}) == 4);
    }

    // 7. Targeted branch-closure pass for Bitwise, Division, Multiplication, Storage, Arithmetic
    {
        // Bitwise: BasicBigInt<2> bitwise_not(a, a) all-ones reserve, bitwise_xor(a, a, b) reserve,
        //          size-2 &= / ^= clearing top limb while keeping low limb, bitwise_and(0, b)
        BasicBigInt<2> b2_ff; b2_ff.resize(2, 0xFFFFFFFFFFFFFFFFULL); b2_ff.m_sign = 1;
        BigIntCore::bitwise_not(b2_ff, b2_ff);
        TEST_ASSERT(b2_ff.size() == 3U && b2_ff.sign() == -1);
        BasicBigInt<2> b2_x{1};
        bigint x4{make_pattern_bigint(4, 101ULL)};
        BigIntCore::bitwise_xor(b2_x, b2_x, x4);
        TEST_ASSERT(b2_x.size() == 4U);
        bigint ba2; ba2.resize(2, 0ULL); ba2.as_span()[0] = 5ULL; ba2.as_span()[1] = 1ULL; ba2.m_sign = 1;
        bigint bb2; bb2.resize(2, 0ULL); bb2.as_span()[0] = 5ULL; bb2.as_span()[1] = 2ULL; bb2.m_sign = 1;
        BigIntCore::bitwise_and(ba2, ba2, bb2);
        TEST_ASSERT(ba2.size() == 1U && ba2[0] == 5ULL);
        bigint xa2; xa2.resize(2, 0ULL); xa2.as_span()[0] = 7ULL; xa2.as_span()[1] = 3ULL; xa2.m_sign = 1;
        bigint xb2; xb2.resize(2, 0ULL); xb2.as_span()[0] = 2ULL; xb2.as_span()[1] = 3ULL; xb2.m_sign = 1;
        BigIntCore::bitwise_xor(xa2, xa2, xb2);
        TEST_ASSERT(xa2.size() == 1U && xa2[0] == 5ULL);
        bigint out_bw;
        BigIntCore::bitwise_and(out_bw, bigint{0}, bb2);
        TEST_ASSERT(out_bw.is_zero());

        // Division: bz_div3by2_raw / bz_div2by1_raw empty/null permutations, odd n empty q/r,
        //           div_mod_core BZ t<2 & r_out==&u, div_qr_signed q==0 / r==0
        auto& arena{BigIntCore::ScratchArena::instance()};
        const BigIntCore::ScratchArena::Scope sc{arena};
        bigint b32{make_pattern_bigint(32, 303ULL)};
        b32.as_span()[31] |= (1ULL << 63U);
        bigint b33{make_pattern_bigint(33, 304ULL)};
        b33.as_span()[32] = 0x8000000000000000ULL;
        bigint a65{make_pattern_bigint(65, 305ULL)};
        std::size_t ql{0}, rl{0};
        BigIntCore::bz_div3by2_raw(std::span<std::uint64_t>{}, nullptr, std::span<std::uint64_t>{}, nullptr,
                                   std::span<const std::uint64_t>{}, b32.as_span(), 16U, arena);
        BigIntCore::bz_div2by1_raw(std::span<std::uint64_t>{}, nullptr, std::span<std::uint64_t>{}, nullptr,
                                   std::span<const std::uint64_t>{}, b32.as_span(), 32U, arena);
        BigIntCore::bz_div2by1_raw(std::span<std::uint64_t>{}, nullptr, std::span<std::uint64_t>{}, nullptr,
                                   b33.as_span(), b33.as_span(), 33U, arena);
        auto bzq{arena.allocate(33U)}, bzr{arena.allocate(66U)};
        BigIntCore::bz_div3by2_raw(bzq, nullptr, bzr, nullptr, a65.as_span().subspan(0, 48), b32.as_span(), 16U, arena);
        BigIntCore::bz_div2by1_raw(bzq, nullptr, bzr, nullptr, a65.as_span().subspan(0, 64), b32.as_span(), 32U, arena);
        // div_mod_core BZ with r_out == &u and t < 2 (clamped to 2)
        bigint a_bz_self{a65};
        BigIntCore::div_mod_core(nullptr, &a_bz_self, a_bz_self, b33);
        TEST_ASSERT(a_bz_self < b33);
        // div_mod_core_knuth(nullptr, nullptr, u < v)
        BigIntCore::div_mod_core_knuth(nullptr, nullptr, bigint{5}, bigint{10});
        bigint u3; u3.resize(3, 1ULL); u3.m_sign = 1;
        bigint v3; v3.resize(3, 2ULL); v3.m_sign = 1;
        BigIntCore::div_mod_core_knuth(nullptr, nullptr, u3, v3);
        // div_qr_signed q==0 and r==0
        BigIntCore::div_qr_signed(q, r, bigint{1}, bigint{5});
        TEST_ASSERT(q.is_zero() && r == 1);
        BigIntCore::div_qr_signed(q, r, bigint{10}, bigint{5});
        TEST_ASSERT(q == 2 && r.is_zero());
        // div_knuth_raw v_len == 1 with q_out high limb becoming 0
        std::array<std::uint64_t, 32> sc_buf{};
        std::array<std::uint64_t, 4> qb{}, rb{};
        std::array<std::uint64_t, 2> u_hi1{10ULL, 1ULL};
        std::array<std::uint64_t, 1> d_two{2ULL};
        BigIntCore::div_knuth_raw(qb, &ql, rb, &rl, u_hi1, d_two, sc_buf);
        TEST_ASSERT(ql == 1U && rl == 0U);

        // Multiplication: Karatsuba s_a=0 / s_b=0, Toom-3 p(-1)==0 / q(-1)==0, mul_schoolbook/karatsuba/toom3 &res==&b, mul_signed b==0
        bigint z{0};
        bigint m_res;
        bigint sa5{make_pattern_bigint(5, 401ULL)}, sb5{make_pattern_bigint(5, 402ULL)};
        bigint sb5_alias{sb5};
        BigIntCore::mul_schoolbook(sb5_alias, sa5, sb5_alias);
        TEST_ASSERT(sb5_alias == sa5 * sb5);
        bigint ka20{make_pattern_bigint(20, 403ULL)}, kb20{make_pattern_bigint(20, 404ULL)};
        bigint kb20_alias{kb20};
        BigIntCore::mul_karatsuba(kb20_alias, ka20, kb20_alias);
        TEST_ASSERT(kb20_alias == ka20 * kb20);
        bigint ta70{make_pattern_bigint(70, 405ULL)}, tb70{make_pattern_bigint(70, 406ULL)};
        bigint tb70_alias{tb70};
        BigIntCore::mul_toom3(tb70_alias, ta70, tb70_alias);
        TEST_ASSERT(tb70_alias == ta70 * tb70);
        BigIntCore::mul_signed(m_res, sa5, z);
        TEST_ASSERT(m_res.is_zero());
        BigIntCore::mul_core(m_res, ka20, sa5);
        TEST_ASSERT(m_res == ka20 * sa5);
        // Karatsuba with a0 == a1 (s_a = 0) and b0 == b1 (s_b = 0)
        bigint k_eq; k_eq.resize(20, 0ULL); k_eq.as_span()[0] = 7ULL; k_eq.as_span()[10] = 7ULL; k_eq.m_sign = 1;
        BigIntCore::mul_karatsuba(m_res, k_eq, ka20);
        BigIntCore::mul_karatsuba(m_res, ka20, k_eq);
        // Toom-3 with a0 + a2 == a1 -> p_m1 == 0
        bigint t_pm1_zero; t_pm1_zero.resize(66, 0ULL);
        t_pm1_zero.as_span()[0] = 1ULL; t_pm1_zero.as_span()[22] = 2ULL; t_pm1_zero.as_span()[44] = 1ULL; t_pm1_zero.m_sign = 1;
        BigIntCore::mul_toom3(m_res, t_pm1_zero, t_pm1_zero);
        TEST_ASSERT(m_res == t_pm1_zero * t_pm1_zero);

        // Arithmetic: add_unsigned_general &res == &b with b_len == a_len; sub_magnitude_core non-alias a_len == b_len
        bigint ag1{make_pattern_bigint(6, 501ULL)}, ag2{make_pattern_bigint(6, 502ULL)};
        BigIntCore::add_unsigned_general(ag2, ag1, ag2);
        ag2.m_sign = 1;
        TEST_ASSERT(ag2.size() >= 6U);

        // Storage: assign_from forcing m_data == nullptr, src_size == 0 into SBO=4
        BasicBigInt<4> sbo_null;
        sbo_null.m_data = nullptr;
        sbo_null.m_capacity = 0;
        sbo_null.m_is_sbo = false;
        sbo_null.assign_from(bigint{0});
        TEST_ASSERT(sbo_null.is_zero() && sbo_null.is_sbo());

        // Storage: assign_from forcing m_data == nullptr, src_size == 2 (and 4) into SBO=4
        BasicBigInt<4> sbo_null2;
        sbo_null2.m_data = nullptr;
        sbo_null2.m_capacity = 0;
        sbo_null2.m_is_sbo = false;
        sbo_null2.assign_from(make_pattern_bigint(2, 601ULL));
        TEST_ASSERT(sbo_null2.size() == 2U && sbo_null2.is_sbo());
        BasicBigInt<4> sbo_null4;
        sbo_null4.m_data = nullptr;
        sbo_null4.m_capacity = 0;
        sbo_null4.m_is_sbo = false;
        sbo_null4.assign_from(make_pattern_bigint(4, 602ULL));
        TEST_ASSERT(sbo_null4.size() == 4U && sbo_null4.is_sbo());

        // Storage: BasicBigInt<0> set_uint64 when m_capacity >= 1 and m_data != nullptr
        BasicBigInt<0> h_reuse;
        h_reuse.set_uint64(11ULL, 1);
        h_reuse.set_uint64(22ULL, 1);
        TEST_ASSERT(h_reuse == 22);

        // Division: bz_div3by2_raw & bz_div2by1_raw with empty q/r AND non-null q_len/r_len
        BigIntCore::bz_div3by2_raw(std::span<std::uint64_t>{}, &ql, std::span<std::uint64_t>{}, &rl,
                                   a65.as_span().subspan(0, 48), b32.as_span(), 16U, arena);
        BigIntCore::bz_div2by1_raw(std::span<std::uint64_t>{}, &ql, std::span<std::uint64_t>{}, &rl,
                                   a65.as_span().subspan(0, 64), b32.as_span(), 32U, arena);
        // div_knuth_raw v_len >= 2 with r_out non-empty & r_len == nullptr, and r_out empty & r_len != nullptr
        std::array<std::uint64_t, 64> ksc{};
        std::array<std::uint64_t, 4> kqb{}, krb{};
        std::array<std::uint64_t, 3> ku{10ULL, 20ULL, 30ULL};
        std::array<std::uint64_t, 2> kv{5ULL, 1ULL};
        BigIntCore::div_knuth_raw(kqb, nullptr, krb, nullptr, ku, kv, ksc);
        BigIntCore::div_knuth_raw(kqb, &ql, std::span<std::uint64_t>{}, &rl, ku, kv, ksc);
        TEST_ASSERT(ql > 0U && rl == 0U);
        // div_knuth_raw where q_out[m] == 0 (top quotient limb trimmed)
        std::array<std::uint64_t, 3> ku_trim{1ULL, 0ULL, 1ULL};
        std::array<std::uint64_t, 2> kv_trim{0ULL, 2ULL};
        BigIntCore::div_knuth_raw(kqb, &ql, krb, &rl, ku_trim, kv_trim, ksc);
        TEST_ASSERT(ql == 1U);

        // Arithmetic: add_unsigned / sub_magnitude_core / add_signed / sub_signed mixed sizes (<=4 vs >4)
        bigint s2_p{make_pattern_bigint(2, 701ULL)};
        bigint b6_p{make_pattern_bigint(6, 702ULL)};
        bigint ar;
        BigIntCore::add_unsigned(ar, s2_p, b6_p);
        BigIntCore::add_unsigned(ar, b6_p, s2_p);
        BigIntCore::add_signed(ar, s2_p, -b6_p);
        BigIntCore::add_signed(ar, -b6_p, s2_p);
        BigIntCore::sub_signed(ar, s2_p, b6_p);
        BigIntCore::sub_signed(ar, b6_p, s2_p);
        BigIntCore::sub_signed(ar, -b6_p, -s2_p);
        BigIntCore::sub_signed(ar, -s2_p, -b6_p);
        TEST_ASSERT(ar.size() > 0U);

        // Multiplication: mul_schoolbook_raw non-empty a + empty b, mul_single_limb empty a
        std::array<std::uint64_t, 4> ms_out{};
        BigIntCore::mul_schoolbook_raw(ms_out, std::span<const std::uint64_t>{kv}, std::span<const std::uint64_t>{});
        BigIntCore::mul_single_limb(m_res, z, 7ULL, 1);
        TEST_ASSERT(m_res.is_zero());
        BigIntCore::mul_karatsuba(m_res, ka20, kb20);
        // mul_block_karatsuba_raw with b_len = 18 >= 16
        auto bm_out{arena.allocate(200U)};
        auto bm_sc{arena.allocate(8192U)};
        BigIntCore::mul_block_karatsuba_raw(bm_out, make_pattern_bigint(40, 801ULL).as_span(),
                                            make_pattern_bigint(18, 802ULL).as_span(), bm_sc);
        // Bitwise: shift_right_positive self-alias size 2 & 4 with small non-zero shift preserving top limb,
        //          and shift_left / right with negative operands & 0
        bigint bl_neg{-make_pattern_bigint(6, 901ULL)};
        TEST_ASSERT((bl_neg >> 0) == bl_neg);
        TEST_ASSERT((bl_neg << 0) == bl_neg);
        TEST_ASSERT((bl_neg >> 1) < 0);
        TEST_ASSERT((bl_neg >> 600) == -1);
    }
}

} // namespace

auto run_test_coverage_edge_cases() -> void {
    std::cout << "[Testing Coverage Edge Cases]\n";
    test_intrinsics_edges();
    test_storage_edges();
    test_arithmetic_edges();
    test_bitwise_edges();
    test_multiplication_edges();
    test_division_edges();
    test_string_conversion_edges();
    test_bigint_facade_and_math_edges();
    test_bigint_facade_and_math_edges_extra();
    test_coverage_deep_edges();
    test_coverage_final_push();
    std::cout << "  -> Coverage edge-case tests completed.\n";
}
