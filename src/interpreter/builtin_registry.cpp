#include "builtin_registry.h"

#include "builtin_ids.h"

#include <cstring>

namespace ski {
namespace builtins {

namespace {

constexpr builtin_signature kNumToNum{
    1, {builtin_kind::Number, builtin_kind::Any, builtin_kind::Any},
    builtin_kind::Number};
constexpr builtin_signature kNumToInt{
    1, {builtin_kind::Number, builtin_kind::Any, builtin_kind::Any},
    builtin_kind::Int};
constexpr builtin_signature kNumToBool{
    1, {builtin_kind::Number, builtin_kind::Any, builtin_kind::Any},
    builtin_kind::Bool};
constexpr builtin_signature kNum2ToNum{
    2, {builtin_kind::Number, builtin_kind::Number, builtin_kind::Any},
    builtin_kind::Number};
constexpr builtin_signature kNum3ToNum{
    3, {builtin_kind::Number, builtin_kind::Number, builtin_kind::Number},
    builtin_kind::Number};
constexpr builtin_signature kIntToInt{
    1, {builtin_kind::Int, builtin_kind::Any, builtin_kind::Any},
    builtin_kind::Int};
constexpr builtin_signature kInt2ToInt{
    2, {builtin_kind::Int, builtin_kind::Int, builtin_kind::Any},
    builtin_kind::Int};

constexpr builtin_spec kSpecs[] = {
    {B_sqrt, "_math", "sqrt", &kNumToNum},
    {B_exp, "_math", "exp", &kNumToNum},
    {B_math_exp2, "_math", "exp2", &kNumToNum},
    {B_math_expm1, "_math", "expm1", &kNumToNum},
    {B_log, "_math", "log", &kNumToNum},
    {B_math_log1p, "_math", "log1p", &kNumToNum},
    {B_abs, "_math", "abs", &kNumToNum},
    {B_sin, "_math", "sin", &kNumToNum},
    {B_cos, "_math", "cos", &kNumToNum},
    {B_tan, "_math", "tan", &kNumToNum},
    {B_asin, "_math", "asin", &kNumToNum},
    {B_acos, "_math", "acos", &kNumToNum},
    {B_atan, "_math", "atan", &kNumToNum},
    {B_atan2, "_math", "atan2", &kNum2ToNum},
    {B_math_sinh, "_math", "sinh", &kNumToNum},
    {B_math_cosh, "_math", "cosh", &kNumToNum},
    {B_math_tanh, "_math", "tanh", &kNumToNum},
    {B_math_asinh, "_math", "asinh", &kNumToNum},
    {B_math_acosh, "_math", "acosh", &kNumToNum},
    {B_math_atanh, "_math", "atanh", &kNumToNum},
    {B_pow, "_math", "pow", &kNum2ToNum},
    {B_floor, "_math", "floor", &kNumToInt},
    {B_ceil, "_math", "ceil", &kNumToInt},
    {B_round, "_math", "round", &kNumToInt},
    {B_trunc, "_math", "trunc", &kNumToInt},
    {B_log2, "_math", "log2", &kNumToNum},
    {B_log10, "_math", "log10", &kNumToNum},
    {B_hypot, "_math", "hypot", &kNum2ToNum},
    {B_min, "_math", "min", nullptr},
    {B_max, "_math", "max", nullptr},
    {B_math_sign, "_math", "sign", &kNumToNum},
    {B_math_clamp, "_math", "clamp", &kNum3ToNum},
    {B_math_fmod, "_math", "fmod", &kNum2ToNum},
    {B_math_mod, "_math", "mod", &kNum2ToNum},
    {B_math_is_nan, "_math", "is_nan", &kNumToBool},
    {B_math_is_inf, "_math", "is_inf", &kNumToBool},
    {B_math_is_finite, "_math", "is_finite", &kNumToBool},
    {B_math_cbrt, "_math", "cbrt", &kNumToNum},
    {B_math_erf, "_math", "erf", &kNumToNum},
    {B_math_erfc, "_math", "erfc", &kNumToNum},
    {B_math_gamma, "_math", "gamma", &kNumToNum},
    {B_math_lgamma, "_math", "lgamma", &kNumToNum},
    {B_math_copysign, "_math", "copysign", &kNum2ToNum},
    {B_math_nextafter, "_math", "nextafter", &kNum2ToNum},
    {B_math_fma, "_math", "fma", &kNum3ToNum},
    {B_math_gcd, "_math", "gcd", &kInt2ToInt},
    {B_math_lcm, "_math", "lcm", &kInt2ToInt},
    {B_math_isqrt, "_math", "isqrt", &kIntToInt},
    {B_math_ipow, "_math", "ipow", &kInt2ToInt},
    {B_math_degrees, "_math", "degrees", &kNumToNum},
    {B_math_radians, "_math", "radians", &kNumToNum},
};

} // namespace

const builtin_spec *builtin_specs(std::size_t &count) {
    count = sizeof(kSpecs) / sizeof(kSpecs[0]);
    return kSpecs;
}

const builtin_spec *find_builtin_spec(int id) {
    for (const builtin_spec &spec : kSpecs) {
        if (spec.id == id)
            return &spec;
    }
    return nullptr;
}

} // namespace builtins
} // namespace ski
