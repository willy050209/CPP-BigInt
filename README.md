# CPP-BigInt

高效、跨標準、零外部依賴的現代 C++ 任意精度整數函式庫 (Arbitrary-Precision Integer Library)。

全面基於 **C++23** 現代標準建構，具備完整編譯期常數求值 (`constexpr`)、`std::expected` 單子式安全錯誤處理與 `std::span` 邊界視圖檢查。

---

## 核心特性

- **樣板化 Small Buffer Optimization (SBO) 雙層架構**：
  - 借鑒 **LLVM SmallVector** 設計，將核心運算邏輯解耦至中介層 `BigIntBase`，上層樣板 `BasicBigInt<SboLimbs>` 僅宣告內聯容量，徹底杜絕多樣板實例化之編譯代碼膨脹（Zero Code Bloat）。
  - **預設 `BigInt` / `bigint`**：256 位元（4 個 64-bit limbs），結構大小為 64 位元組剛好對齊單一 L1 快取行，享有 **0 次 Heap 動態記憶體配置**；即使以 `BasicBigInt<0/1/2>` 配置極小 SBO，亦透過 `reserve()` 容量防衛確保跨肢數運算安全。
  - **專用別名 `BigInt512` / `bigint512`**：8 limbs（512 位元，96 位元組），為 SHA-512、Curve25519、Ed448 及 512-bit 密碼學運算提供完全零堆疊配置的棧上運算保障。
  - **異質運算與右值取負**：支援不同 SBO 容量型別無縫混算（回傳型別嚴格由 LHS 決定），且單元取負支援右值暫存緩衝區原地重用（`operator-() &&`）。
  - 數值擴展時自動平滑晉升至動態陣列；運算回縮至 SBO 容量以內時自動退回 SBO，維持極高快取局部性。
- **C++23 型別安全與無例外單子式錯誤處理 (`std::expected` & Concepts)**：
  - **Concepts 型別約束與防誤轉**：以 `std::signed_integral` / `std::unsigned_integral` 取代傳統 SFINAE，並對 `bool`、`std::bitset<N>` 與字串建構子標註 `explicit`，杜絕隱式截斷或非預期轉換。
  - **無例外錯誤恢復介面 (`BigIntError`)**：提供 `try_from_string()`、`try_from_binary_string()`、`try_to_int64()`、`try_to_uint64()` 與 `numeric::try_isqrt()`，回傳 `std::expected<T, BigIntError>`。
  - **生命週期與邊界安全**：底層 `BigIntBase` 提供 `as_span()`、`capacity_span()` 與 `inline_span()`，並以 `NUMERIC_LIFETIMEBOUND`（MSVC 展開為 `[[msvc::lifetimebound]]`）標註衍生指標與視圖，搭配 `std::unique_ptr` RAII 管理堆積陣列。
- **高效數值運算法與硬體原語加速**：
  - **標量與對稱加減法 (~3.0 ns ~ 5 ns)**：針對 1-limb / 2-limb 標量運算提供純暫存器 `+=` / `-=` 快速路徑，並直接編譯為硬體進位/借位指令（MSVC `_addcarry_u64` / `_subborrow_u64`，GCC/Clang `__builtin_addcll` / `__builtin_subcll`），配合 SBO 4-limb 完全無分支展開路徑（`add_unsigned_sbo4` / `sub_unsigned_sbo4`）及 Direct-Result / Move-Reuse 機制。
  - **三層階梯式乘法**：
    1. 小整數（$N \le 16$ limbs / 1024 bits）：高度展開與向量化之 **Schoolbook 乘法**（當長度總和 $\le$ SBO 容量時，使用純棧上 SBO 緩衝區，0 Heap 配置，~12 ns）。
    2. 中整數（$16 < N \le 64$ limbs / 1024 ~ 4096 bits）：**Karatsuba / Block Karatsuba 分治演算法** ($O(N^{1.585})$)。
    3. 大整數（$N \ge 64$ limbs / $\ge$ 4096 bits）：**Toom-Cook 3 (Toom-3) 分治演算法** ($O(N^{1.465})$)。
    - 遞迴運算由線程局部無鎖指標穩定分塊 `ScratchArena` 管理，達成 0 次 Heap 動態配置。
  - **除法與取模**：**雙階派發體系**，小於 32 limbs（2,048 位元）或短商數情形採用改良版 Knuth Algorithm D（支援原地零配置除/模）；大於等於 32 limbs 自動啟用零配置切片版 **Burnikel-Ziegler $D_{2n,n} / D_{3n,2n}$ 分治除法** ($O(M(N) \log N)$)。
  - **SIMD 友好位元運算與無分支比較**：就地位元運算（`&=`, `|=`, `^=`）採 `NUMERIC_RESTRICT` 4x 展開（65,536-bit 僅 160 ns，領先 GMP 2.2x）；`shld64` / `shrd64` 消除迴圈分支；1/2/4-limb 比較特化達 **~1.98 ns**。
- **極致字串序列化與解析 (0-Heap & 分治轉換)**：
  - **十進位格式化**：
    - 單肢極速路徑（$N = 1$）：結合 `digits10_u64` 二分搜尋常數求長度、32 位元倒數除法 chunking 與 2-Digit LUT 雙字元寫入，延遲僅 **~36.1 ns**，超越 .NET 10 Native AOT（~62.4 ns）。
    - 中小數值（$\le$ 1024 位元）：直接棧上 512-byte 逆向格式化 + 2-Digit LUT，0 初步 Heap 配置。
    - 超大數值（$> 1024$ 位元）：採用 $10^{19}$ 乘法求逆與分治冪次切分，64K-bit 序列化僅需 **0.42 ms**（領先 MPIR 2.49x、.NET 10 AOT 8.4x）。
  - **十進位解析**：採用 19-digit 區塊 Horner 累積與二分樹狀平衡折疊（`Pow10Cache` 快取），兼顧中小字串零配置與超大數極速解析。
- **豐富的運算子支援**：
  - 算術運算：`+`, `-`, `*`, `/`, `%`, `++`, `--` 及複合賦值運算子（全面支援自我別名安全性、4-overload Direct-Result 與 Move-Reuse 零拷貝）。
  - 位元運算：`&`, `|`, `^`, `~`, `<<`, `>>`（完整二補數 Two's Complement 語意，負數移位拋出 `std::invalid_argument`）。
  - 比較與邏輯：`==`, `!=`, `<`, `<=`, `>`, `>=`, `&&`, `||`, `!`（支援 C 語言「非零即真」語意）。
  - 跨型別混算：無縫與所有原生整數型態（`int8_t` ~ `uint64_t`）混合運算與比較。
- **標準 C-ABI (`extern "C"`) 與正式 .NET 跨語言函式庫**：
  - 提供獨立動態庫 `bigint_c.dll` / `libbigint_c.so` 與標頭檔 `numeric/c_api.h`（發行版 `dist/bigint_c.h`）。
  - **正式 .NET 10 跨語言封裝 (`Numeric.BigInt`)**：完整支援 **C# 14**、**F# 10** 與 **VB.NET 10**，提供不可變 `BigInt` 類別（含完整運算子重載與 VB `\` 整數除法）、`SafeHandle` 自動資源安全管理、零設定動態庫探查器 `NativeResolver`，以及 **0 Bytes GC 配置** 的 `ref struct BigIntScope` 與 `BigIntSbo256` 堆疊運算層。
  - 透過 .NET 10 `[LibraryImport]` P/Invoke 實測，相較原生 `System.Numerics.BigInteger` 獲得 **2.8x ~ 6.9x** 加速並徹底消弭託管堆積配置（[docs/dotnet.md](docs/dotnet.md)）。
- **進階擴充支援**：
  - **整數數學函式 (`numeric/BigIntMath.hpp`)**：`abs`, `try_isqrt`, `isqrt`, `sqrt`, `icbrt`, `cbrt`, `pow`, `gcd`, `lcm`（同時支援 `numeric::` 與 `std::` 命名空間；`gcd` / `pow` 採用純尾位置累加遞迴）。
  - **位元集合互轉 (`numeric/Bitset.hpp`)**：支援任意寬度 `std::bitset<N>` 雙向轉換，負數嚴格遵循標準二補數延伸。
  - **現代格式化與容器**：支援 `std::format` 及 `std::hash<numeric::BasicBigInt<SboLimbs>>`（可直接作為 `std::unordered_set` / `std::unordered_map` 的 Key）。

---

## 效能基準評測 (Benchmark Highlights)

專案內建跨語言/函式庫分層基準測試套件（詳見 [BENCHMARK_REPORT.md](benchmarks/results/BENCHMARK_REPORT.md)），在 Windows 11 x64 (MSVC 19.51) 經 7 樣本中位數（7-Sample Median）穩定實測高階語法（Layer 2: Idiomatic Syntax）：

| 運算項目 (Operation) | 位數 (Bits) | CPP-BigInt (ns/op) | C++ GMP / MPIR (ns/op) | .NET 10 AOT (ns/op) | .NET 10 JIT (ns/op) | Python 3.13 (ns/op) | 加速比 (vs .NET AOT) | 加速比 (vs GMP) |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| **Add** | 64 | **5.1** | 65.0 | 24.7 | 59.2 | 46.1 | 🚀 **4.88x** | 🚀 **12.85x** |
| **Sub** | 64 | **5.1** | 73.7 | 28.4 | 51.6 | 43.5 | 🚀 **5.55x** | 🚀 **14.41x** |
| **Mul** | 64 | **2.2** | 62.5 | 36.4 | 111.7 | 53.9 | 🚀 **16.28x** | 🚀 **27.97x** |
| **ToString_10** | 64 | **36.3** | 81.0 | 63.0 | 142.6 | 64.7 | 🚀 **1.73x** | 🚀 **2.23x** |
| **Add** | 128 | **5.0** | 65.9 | 37.7 | 70.1 | 68.6 | 🚀 **7.54x** | 🚀 **13.18x** |
| **Sub** | 128 | **4.7** | 67.7 | 36.7 | 87.3 | 47.3 | 🚀 **7.76x** | 🚀 **14.32x** |
| **Mul** | 128 | **24.7** | 64.2 | 31.1 | 79.8 | 67.1 | 🚀 **1.26x** | 🚀 **2.59x** |
| **Add** | 256 | **8.3** | 69.3 | 35.8 | 57.7 | 50.5 | 🚀 **4.30x** | 🚀 **8.32x** |
| **Sub** | 256 | **10.4** | 74.9 | 33.5 | 107.9 | 57.4 | 🚀 **3.23x** | 🚀 **7.22x** |
| **Mul** | 256 | **55.5** | 74.3 | 71.1 | 160.8 | 101.4 | 🚀 **1.28x** | 🚀 **1.34x** |
| **ToString_10** | 256 | **97.8** | 185.4 | 128.7 | 361.7 | 158.3 | 🚀 **1.32x** | 🚀 **1.90x** |
| **Div (BZ)** | 65536 | **121.5 µs** | 42.1 µs | 378.8 µs | 349.3 µs | 389.3 µs | 🚀 **3.12x** | 0.35x |
| **Mod (BZ)** | 65536 | **127.9 µs** | 42.8 µs | 295.6 µs | 377.3 µs | 744.7 µs | 🚀 **2.31x** | 0.33x |
| **ToString_10** | 65536 | **424.0 µs** | 180.7 µs | 3564.1 µs | 4706.8 µs | 1522.8 µs | 🚀 **8.41x** | 0.43x |
| **FromString_10** | 65536 | **246.7 µs** | 249.2 µs | 623.6 µs | 734.8 µs | 671.1 µs | 🚀 **2.53x** | 🚀 **1.01x** |
| **Mul** | 65536 | **177.4 µs** | 63.8 µs | 451.8 µs | 544.2 µs | 716.9 µs | 🚀 **2.55x** | 0.36x |

> **核心優勢**：在密碼學最常見的 64 ~ 256 位元區間，`CPP-BigInt` 憑藉可配置 SBO 與棧上無除法格式化達成 0 次堆積記憶體配置，加減法在暫存器中僅需 **~5 ns**，全面超越 .NET 10 Native AOT (4x ~ 7x) 與 GMP (8x ~ 14x)；而在 65,536 超大規模位元下，Burnikel-Ziegler 分治除法、分治十進位轉換與 Karatsuba/Toom-3 乘法展現極佳擴展性，大幅超越 .NET 10 與 Python。

### Raspberry Pi 5 (ARM64 / Cortex-A76) 實機亮點

詳見獨立報告 [BENCHMARK_REPORT_ARM64_PI5.md](benchmarks/results/BENCHMARK_REPORT_ARM64_PI5.md)（`g++ 14.2.0 -O3`, `.NET 10.0.405`, `Python 3.13.5`, `throttled=0x0`）：

- **AArch64 `div128_64` 原生最佳化**（消除 libgcc `__udivti3` / `__umodti3`）：64-bit `Div` **33.62 → 19.06 ns (1.76x)**、`Mod` **27.09 → 20.21 ns (1.34x)**，中位數除法（128–1024b）全面提升 **1.11x – 1.15x**。
- **小位數全面領先**：64-bit `Add` **18.7 ns**（vs GMP 39.7 ns **2.13x**、.NET AOT 62.8 ns **3.36x**、Python 129.6 ns **6.93x**）、`ToString_10` **52.1 ns**（vs GMP **3.12x**、.NET AOT **2.12x**）。
- **大位數高擴展性**：65,536-bit `Mul` **546 µs**（vs .NET AOT **3.22x**）、`Div` **327 µs**（vs .NET AOT **3.17x**）、`ToString_10` **1.27 ms**（vs .NET AOT **7.83x**、Python **2.58x**）。
- **覆蓋率與原生庫**：WSL `x86_64`（Lines **99.3%**, Branches **95.1%**）與 Pi 5 `aarch64`（Lines **99.3%**, Branches **95.2%**）雙平台皆通過 >=95% 嚴格門檻；NuGet 套件現內建 `win-x64`、`linux-x64` 與 `linux-arm64` 三平台原生庫。

---

## 快速開始

### 引入方式

#### 1. CMake 目錄引入 (Header-only)
```cmake
add_subdirectory(CPP-BigInt)
target_link_libraries(your_target PRIVATE bigint)
```

#### 2. 單一標頭檔引入 (Single Header)
函式庫源碼已全面模組化為 `include/numeric/detail/` 子模組（`Intrinsics`, `Storage`, `Arithmetic`, `Bitwise`, `Multiplication`, `Division`, `StringConversion`），平時便於單元維護；發行時可直接使用自動拓撲去重打包之單一標頭檔 `dist/bigint.hpp`：
```cpp
#include "dist/bigint.hpp"
```

#### 3. C++20 模組引入 (C++20 Module)
```cpp
import bigint;
```

#### 4. C-ABI、舊版 C++（C++11～20）與正式 .NET 跨語言函式庫引入 (C# 14 / F# 10 / VB.NET 10)
核心標頭檔全面要求 **C++23**；若需於 **舊版 C++（C++11～20）**、純 C 或 Python / Rust / Go / .NET 呼叫，可透過 C-ABI 匯出腳本一鍵建置並封裝獨立 SDK（含 `bigint_c.h`、`bigint_c.dll` / `libbigint_c.so` 與多語言範例）：
```bash
python scripts/export_c_api.py --verify
```
若需於 .NET 10 中作為 `System.Numerics.BigInteger` 的高速替代方案，可直接引用解決方案 [`dotnet/NumericBigInt.slnx`](dotnet/NumericBigInt.slnx) 或打包 NuGet 套件：
```powershell
dotnet.exe build dotnet\NumericBigInt.slnx -c Release
dotnet.exe pack dotnet\src\Numeric.BigInt\Numeric.BigInt.csproj -c Release -o dotnet\artifacts
```

#### 5. 單一檔案打包與檢查工具
```powershell
# 自動依拓撲排序打包為 dist/bigint.hpp 並濾除重複標頭
python scripts/bundle_header.py

# 匯出 C++20 Module Interface Unit dist/bigint.ixx
python scripts/export_module.py

# 完整打包檢查
python scripts/test_packaging.py
```

---

### 範例程式碼

```cpp
#include <numeric/BigInt.hpp>
#include <numeric/BigIntMath.hpp>
#include <numeric/Bitset.hpp>
#include <iostream>

int main() {
    // 1. SBO 支援（256-bit / 4 limbs 內 0 次 Heap 配置）
    numeric::bigint a = 42;
    numeric::bigint b("123456789012345678901234567890");

    // 2. 混合四則運算
    numeric::bigint c = a * b + 1000;
    std::cout << "c = " << c << std::endl;

    // 3. 常數代理
    numeric::bigint zero = numeric::bigint::zero;
    numeric::bigint one  = numeric::bigint::one();

    // 4. 數學函式
    numeric::bigint root = numeric::isqrt(numeric::bigint("100000000000000000000")); // 10^10
    numeric::bigint g = numeric::gcd(numeric::bigint(48), numeric::bigint(18));     // 6
    std::cout << "isqrt = " << root << ", gcd = " << g << std::endl;

    // 5. bitset 轉換
    numeric::bigint neg(-42);
    std::bitset<16> bs16 = numeric::to_bitset<16>(neg); // 二補數
    std::cout << "-42 in 16-bit: " << bs16 << std::endl;

    return 0;
}
```

---

## C++23 環境需求與特性矩陣

本專案嚴格要求 **C++23**（CMake 預設 `CMAKE_CXX_STANDARD 23`；MSVC 使用 `/std:c++latest`，GCC / Clang 使用 `-std=c++23`）：

| 特性 | 實作機制與標準要求 | 支援狀態 |
| :--- | :--- | :---: |
| 任意精度與 256-bit SBO | `BigIntBase` (32B) + `BasicBigInt<SboLimbs>` `std::array` | ✔ (C++23) |
| 硬體原語與 `<bit>` 支援 | `ADC`/`SBB`/`MUL64`/`DIV128` + `std::countl_zero` / `std::bit_width` | ✔ (C++23) |
| 邊界安全視圖與生命週期標註 | `std::span` (`as_span`, `capacity_span`) + `[[msvc::lifetimebound]]` | ✔ (C++23) |
| 型別約束與安全介面 | `std::signed_integral` / `std::unsigned_integral` Concepts + `[[nodiscard]]` | ✔ (C++23) |
| 無例外單子式錯誤處理 | `std::expected<T, BigIntError>` (`try_from_string`, `try_to_int64`, `try_isqrt`) | ✔ (C++23) |
| 字串視圖 `numeric::string_view` | `std::string_view` 型別別名（零拷貝） | ✔ (C++23) |
| `constexpr` 編譯期常數求值 | 核心建構子、四則、比較與位元運算 | ✔ (C++23) |
| `std::format` 格式化輸出 | `std::formatter<numeric::BasicBigInt<SboLimbs>, CharT>`（依 `<version>` 探測） | ✔ (C++23) |

---

## API 文件

API 技術參考手冊已收錄於 [docs/](docs/README.md)：

- [API 總覽與目錄導覽 (Table of Contents)](docs/README.md)
- [numeric::bigint 類別手冊](docs/bigint/index.md)
  - [建構函式全覽](docs/bigint/constructors.md)
  - [屬性與狀態檢測](docs/bigint/properties.md)
  - [型別轉換與字串化](docs/bigint/conversions.md)
  - [運算子重載](docs/bigint/operators.md)
  - [靜態解析與常數代理](docs/bigint/parsing.md)
- [高精度數論與數學函式 (`numeric/BigIntMath.hpp`)](docs/math.md)
- [std::bitset 泛型互轉 (`numeric/Bitset.hpp`)](docs/bitset.md)
- [C++ 標準庫擴充特化 (std::hash, std::formatter)](docs/extensions.md)
- [編譯設定與巨集環境 (`numeric/Config.hpp`)](docs/config.md)
- [C-ABI 跨語言介面手冊 (Python, Rust, .NET FFI)](docs/c_api.md)
- [.NET 10 跨語言封裝函式庫手冊 (`Numeric.BigInt` for C#, F#, VB.NET)](docs/dotnet.md)
- [跨語言效能評測報告 — Windows x64 (Benchmark Report)](benchmarks/results/BENCHMARK_REPORT.md)
- [跨語言效能評測報告 — Raspberry Pi 5 ARM64](benchmarks/results/BENCHMARK_REPORT_ARM64_PI5.md)

---

## 授權條款

本專案採用 MIT 授權條款。詳見 [LICENSE](LICENSE)。
