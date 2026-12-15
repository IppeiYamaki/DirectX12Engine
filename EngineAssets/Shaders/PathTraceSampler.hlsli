// パストレースの乱数（PT6 の 6b。計画 final_pt6.md の 3。問 T34 の A・T35 の A）。PathTrace.hlsli の PathTraceRandom が、帯の「乱数」（g_ptSampler）で選んで呼ぶ。
// Sobol: 4 次元の Sobol の点を、画素ごとにかき混ぜて使う。次元は 4 つずつの組に分け、組ごとに、
//   1. サンプルの番号を、画素と組から作った種で混ぜる（ビットの木の入れ替え。2 の冪の個数ごとの塊は、塊のまま並びだけが替わる）、
//   2. 混ぜた番号の Sobol の点の、組の中の次元の値を取り、
//   3. その値を、画素と組と次元から作った種で同じく混ぜる（Owen の形のかき混ぜ。層に分かれる形は保つ）。
// こうすると、1 つの組の 4 つの次元は、どの画素でも 2^k 個ごとに層に分かれ、組と組の間はハッシュと同じく独立に近い。
// 方向数は LT12 の tests/scripts/gen_sobol.py で作った（1 次元目は桁の裏返し、2〜4 次元目は次数 1〜3 の原始多項式）。変えたら Tests12 の組 pt-sampler も見る。
// PathTrace.hlsli の PathTraceHash の後で読む。
#ifndef ENGINE_PATH_TRACE_SAMPLER_HLSLI
#define ENGINE_PATH_TRACE_SAMPLER_HLSLI

// 乱数の形（C++ の PathTraceSampler と同じ値）
static const uint PATH_TRACE_SAMPLER_SOBOL = 0; // 4 次元の Sobol + 画素ごとのかき混ぜ（既定）
static const uint PATH_TRACE_SAMPLER_HASH = 1;  // 画素とサンプルの番号と次元のハッシュ（PT5 までの形。比べ用）

// 1 つの組の次元の数と、方向数の桁の数
static const uint PATH_TRACE_SOBOL_DIMENSIONS = 4;
static const uint PATH_TRACE_SOBOL_BITS = 32;
// 次元の番号を組に分ける前に足す数。次元 0・1（画素の中の位置）は組 0 の 3・4 次元目になり、次元 2（PathTraceCS.hlsl の PATH_TRACE_FIRST_BOUNCE_DIMENSION）
// からの反射ごとの 16 次元（PATH_TRACE_DIMENSIONS_PER_BOUNCE）は、組の頭から 4 つの組（BSDF 3 + ロシアンルーレット、環境 4、点とスポットの候補 4、
// 候補の選び + 発光面 3）になる
static const uint PATH_TRACE_SOBOL_DIMENSION_OFFSET = 2;

// 方向数（4 次元 × 32 ビット。上の桁から）
static const uint kPathTraceSobolDirections[PATH_TRACE_SOBOL_DIMENSIONS * PATH_TRACE_SOBOL_BITS] = {
    // 1 次元目
    0x80000000u, 0x40000000u, 0x20000000u, 0x10000000u, 0x08000000u, 0x04000000u, 0x02000000u, 0x01000000u,
    0x00800000u, 0x00400000u, 0x00200000u, 0x00100000u, 0x00080000u, 0x00040000u, 0x00020000u, 0x00010000u,
    0x00008000u, 0x00004000u, 0x00002000u, 0x00001000u, 0x00000800u, 0x00000400u, 0x00000200u, 0x00000100u,
    0x00000080u, 0x00000040u, 0x00000020u, 0x00000010u, 0x00000008u, 0x00000004u, 0x00000002u, 0x00000001u,
    // 2 次元目
    0x80000000u, 0xC0000000u, 0xA0000000u, 0xF0000000u, 0x88000000u, 0xCC000000u, 0xAA000000u, 0xFF000000u,
    0x80800000u, 0xC0C00000u, 0xA0A00000u, 0xF0F00000u, 0x88880000u, 0xCCCC0000u, 0xAAAA0000u, 0xFFFF0000u,
    0x80008000u, 0xC000C000u, 0xA000A000u, 0xF000F000u, 0x88008800u, 0xCC00CC00u, 0xAA00AA00u, 0xFF00FF00u,
    0x80808080u, 0xC0C0C0C0u, 0xA0A0A0A0u, 0xF0F0F0F0u, 0x88888888u, 0xCCCCCCCCu, 0xAAAAAAAAu, 0xFFFFFFFFu,
    // 3 次元目
    0x80000000u, 0xC0000000u, 0x60000000u, 0x90000000u, 0xE8000000u, 0x5C000000u, 0x8E000000u, 0xC5000000u,
    0x68800000u, 0x9CC00000u, 0xEE600000u, 0x55900000u, 0x80680000u, 0xC09C0000u, 0x60EE0000u, 0x90550000u,
    0xE8808000u, 0x5CC0C000u, 0x8E606000u, 0xC5909000u, 0x6868E800u, 0x9C9C5C00u, 0xEEEE8E00u, 0x5555C500u,
    0x8000E880u, 0xC0005CC0u, 0x60008E60u, 0x9000C590u, 0xE8006868u, 0x5C009C9Cu, 0x8E00EEEEu, 0xC5005555u,
    // 4 次元目
    0x80000000u, 0xC0000000u, 0x20000000u, 0x50000000u, 0xF8000000u, 0x74000000u, 0xA2000000u, 0x93000000u,
    0xD8800000u, 0x25400000u, 0x59E00000u, 0xE6D00000u, 0x78080000u, 0xB40C0000u, 0x82020000u, 0xC3050000u,
    0x208F8000u, 0x51474000u, 0xFBEA2000u, 0x75D93000u, 0xA0858800u, 0x914E5400u, 0xDBE79E00u, 0x25DB6D00u,
    0x58800080u, 0xE54000C0u, 0x79E00020u, 0xB6D00050u, 0x800800F8u, 0xC00C0074u, 0x200200A2u, 0x50050093u,
};

// 32 ビットの値を、種で並べ替える。出力の桁 k は、入力の桁 k 以下だけで決まる（下の桁から上の桁へ効く）。裏返した値に使うと、上の桁が下の桁を決める木の入れ替えになる
uint PermutePathTraceSobolBits(uint value, uint seed)
{
    value += seed;
    value ^= value * 0x6C50B47Cu;
    value ^= value * 0xB82F1E52u;
    value ^= value * 0xC7AFE638u;
    value ^= value * 0x8D22F6E6u;
    return value;
}

// 木の入れ替え（Owen の形のかき混ぜ）。[0, 1) の値の上の桁から、桁ごとに、それより上の桁で決まる入れ替えをする
uint ScramblePathTraceSobolBits(uint value, uint seed)
{
    return reversebits(PermutePathTraceSobolBits(reversebits(value), seed));
}

// Sobol の点の 1 つの次元の値（32 ビット。index の立っている桁の方向数の排他的論理和）
uint EvaluatePathTraceSobol(uint index, uint component)
{
    uint result = 0u;
    const uint base = component * PATH_TRACE_SOBOL_BITS;
    [loop] for (uint bit = 0u; index != 0u; ++bit, index >>= 1u)
    {
        if ((index & 1u) != 0u)
        {
            result ^= kPathTraceSobolDirections[base + bit];
        }
    }
    return result;
}

// 画素とサンプルの番号と次元から、かき混ぜた Sobol の 0 以上 1 未満の値を作る（上位 24 ビットを使う）
float SamplePathTraceSobol(uint2 pixel, uint sampleIndex, uint dimension)
{
    const uint pixelSeed = PathTraceHash(pixel.x ^ PathTraceHash(pixel.y ^ 0x632BE5ABu));
    const uint shifted = dimension + PATH_TRACE_SOBOL_DIMENSION_OFFSET;
    const uint group = shifted / PATH_TRACE_SOBOL_DIMENSIONS;
    const uint component = shifted % PATH_TRACE_SOBOL_DIMENSIONS;
    const uint groupSeed = PathTraceHash(pixelSeed ^ PathTraceHash(group + 0x9E3779B9u));
    const uint shuffled = ScramblePathTraceSobolBits(sampleIndex, groupSeed);
    const uint value = ScramblePathTraceSobolBits(EvaluatePathTraceSobol(shuffled, component), PathTraceHash(groupSeed ^ (component + 1u)));
    return float(value >> 8u) * (1.0f / 16777216.0f);
}

#endif // ENGINE_PATH_TRACE_SAMPLER_HLSLI
