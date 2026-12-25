# benchmarks/CMakeLists.txt

# Helper macro for benchmark optimization flags
function(bigint_set_bench_opts target_name)
    if(MSVC)
        target_compile_options(${target_name} PRIVATE /O2 /Oi /Ot /Gy)
    else()
        target_compile_options(${target_name} PRIVATE -O3)
    endif()
endfunction()

# 1. Target: bench_bigint (Zero-dependency, always builds)
add_executable(bench_bigint
    "${CMAKE_CURRENT_SOURCE_DIR}/cpp/bench_bigint.cpp"
)
target_include_directories(bench_bigint PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/../include"
)
target_link_libraries(bench_bigint PRIVATE bigint)
bigint_set_bench_opts(bench_bigint)

# 2. Target: bench_boost (Boost.Multiprecision cpp_int)
find_path(BOOST_INCLUDE_DIR NAMES boost/multiprecision/cpp_int.hpp
    PATHS
    "$ENV{BOOST_ROOT}/include"
    "$ENV{BOOST_ROOT}"
    "$ENV{VCPKG_ROOT}/installed/x64-windows/include"
    "C:/vcpkg/installed/x64-windows/include"
    "D:/vcpkg/installed/x64-windows/include"
)

if(BOOST_INCLUDE_DIR)
    message(STATUS "[Benchmark] Found Boost.Multiprecision in ${BOOST_INCLUDE_DIR}")
    add_executable(bench_boost
        "${CMAKE_CURRENT_SOURCE_DIR}/cpp/bench_boost.cpp"
    )
    target_include_directories(bench_boost PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
        "${BOOST_INCLUDE_DIR}"
    )
    bigint_set_bench_opts(bench_boost)
else()
    message(STATUS "[Benchmark] Boost.Multiprecision not found (optional)")
endif()

# 3. Target: bench_gmp (C++ GMP / MPIR)
find_path(GMP_INCLUDE_DIR NAMES gmpxx.h gmp.h
    PATHS
    "${CMAKE_CURRENT_SOURCE_DIR}/deps/mpir/include"
    "$ENV{GMP_ROOT}/include"
    "$ENV{GMP_ROOT}"
    "$ENV{VCPKG_ROOT}/installed/x64-windows/include"
    "C:/vcpkg/installed/x64-windows/include"
    "D:/vcpkg/installed/x64-windows/include"
)

find_library(GMP_C_LIB NAMES gmp mpir libgmp libmpir
    PATHS
    "${CMAKE_CURRENT_SOURCE_DIR}/deps/mpir/lib"
    "$ENV{GMP_ROOT}/lib"
    "$ENV{GMP_ROOT}"
    "$ENV{VCPKG_ROOT}/installed/x64-windows/lib"
    "C:/vcpkg/installed/x64-windows/lib"
    "D:/vcpkg/installed/x64-windows/lib"
)

find_library(GMPXX_LIB NAMES gmpxx libgmpxx
    PATHS
    "${CMAKE_CURRENT_SOURCE_DIR}/deps/mpir/lib"
    "$ENV{GMP_ROOT}/lib"
    "$ENV{GMP_ROOT}"
    "$ENV{VCPKG_ROOT}/installed/x64-windows/lib"
    "C:/vcpkg/installed/x64-windows/lib"
    "D:/vcpkg/installed/x64-windows/lib"
)

if(GMP_INCLUDE_DIR AND GMP_C_LIB)
    message(STATUS "[Benchmark] Found GMP in ${GMP_INCLUDE_DIR}, c_lib: ${GMP_C_LIB}, cxx_lib: ${GMPXX_LIB}")
    add_executable(bench_gmp
        "${CMAKE_CURRENT_SOURCE_DIR}/cpp/bench_gmp.cpp"
    )
    target_include_directories(bench_gmp PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
        "${GMP_INCLUDE_DIR}"
    )
    if(GMPXX_LIB)
        target_link_libraries(bench_gmp PRIVATE ${GMPXX_LIB} ${GMP_C_LIB})
    else()
        target_link_libraries(bench_gmp PRIVATE ${GMP_C_LIB})
    endif()
    bigint_set_bench_opts(bench_gmp)
else()
    message(STATUS "[Benchmark] GMP not found (optional)")
endif()

# 4. Target: bench_layer1_kernels (Pure Arithmetic Kernels)
add_executable(bench_layer1_kernels
    "${CMAKE_CURRENT_SOURCE_DIR}/cpp/bench_layer1_kernels.cpp"
)
target_include_directories(bench_layer1_kernels PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/../include"
)
target_link_libraries(bench_layer1_kernels PRIVATE bigint)
if(GMP_INCLUDE_DIR AND GMP_C_LIB)
    target_include_directories(bench_layer1_kernels PRIVATE "${GMP_INCLUDE_DIR}")
    target_link_libraries(bench_layer1_kernels PRIVATE ${GMP_C_LIB})
endif()
bigint_set_bench_opts(bench_layer1_kernels)

# 5. Target: bench_layer3_overhead (Allocation & Representation Cost Decomposition)
add_executable(bench_layer3_overhead
    "${CMAKE_CURRENT_SOURCE_DIR}/cpp/bench_layer3_overhead.cpp"
)
target_include_directories(bench_layer3_overhead PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/../include"
)
target_link_libraries(bench_layer3_overhead PRIVATE bigint)
bigint_set_bench_opts(bench_layer3_overhead)

# 6. Target: bench_layer4_scaling (Algorithm Crossover & Asymptotic Scaling)
add_executable(bench_layer4_scaling
    "${CMAKE_CURRENT_SOURCE_DIR}/cpp/bench_layer4_scaling.cpp"
)
target_include_directories(bench_layer4_scaling PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/../include"
)
target_link_libraries(bench_layer4_scaling PRIVATE bigint)
bigint_set_bench_opts(bench_layer4_scaling)
