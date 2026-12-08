#include "builtins_internal.h"

#include "builtins_ordering.h"

#include <complex>

const char *math_builtin_name(int functype) {
    switch (functype) {
        case B_sin: return "sin";
        case B_cos: return "cos";
        case B_tan: return "tan";
        case B_asin: return "asin";
        case B_acos: return "acos";
        case B_atan: return "atan";
        case B_atan2: return "atan2";
        case B_math_exp2: return "std.math.exp2";
        case B_math_expm1: return "std.math.expm1";
        case B_math_log1p: return "std.math.log1p";
        case B_math_sinh: return "std.math.sinh";
        case B_math_cosh: return "std.math.cosh";
        case B_math_tanh: return "std.math.tanh";
        case B_math_asinh: return "std.math.asinh";
        case B_math_acosh: return "std.math.acosh";
        case B_math_atanh: return "std.math.atanh";
        case B_math_erf: return "std.math.erf";
        case B_math_erfc: return "std.math.erfc";
        case B_math_gamma: return "std.math.gamma";
        case B_math_lgamma: return "std.math.lgamma";
        case B_math_copysign: return "std.math.copysign";
        case B_math_nextafter: return "std.math.nextafter";
        case B_math_fma: return "std.math.fma";
        case B_math_isqrt: return "std.math.isqrt";
        case B_complex_exp: return "std._complex.exp";
        case B_complex_log: return "std._complex.log";
        case B_complex_sqrt: return "std._complex.sqrt";
        case B_complex_sin: return "std._complex.sin";
        case B_complex_cos: return "std._complex.cos";
        case B_complex_tan: return "std._complex.tan";
        case B_complex_sinh: return "std._complex.sinh";
        case B_complex_cosh: return "std._complex.cosh";
        case B_complex_tanh: return "std._complex.tanh";
        case B_complex_pow: return "std._complex.pow";
        case B_pow: return "pow";
        case B_floor: return "floor";
        case B_ceil: return "ceil";
        case B_round: return "round";
        case B_trunc: return "trunc";
        case B_log2: return "log2";
        case B_log10: return "log10";
        case B_hypot: return "hypot";
        case B_min: return "min";
        case B_max: return "max";
        case B_math_sign: return "std.math.sign";
        case B_math_clamp: return "std.math.clamp";
        case B_math_fmod: return "std.math.fmod";
        case B_math_mod: return "std.math.mod";
        case B_math_is_nan: return "std.math.is_nan";
        case B_math_is_inf: return "std.math.is_inf";
        case B_math_is_finite: return "std.math.is_finite";
        case B_math_cbrt: return "std.math.cbrt";
        case B_math_gcd: return "std.math.gcd";
        case B_math_lcm: return "std.math.lcm";
        case B_math_degrees: return "std.math.degrees";
        case B_math_radians: return "std.math.radians";
        case B_math_ipow: return "std.math.ipow";
        case B_pow_numeric: return "**";
        default: return "math function";
    }
}

static value_t *complex_pair_result(double re, double im) {
    struct list_value_t *pair = newtupleval();
    pair->payload->items.push_back(newfloatval(re));
    pair->payload->items.push_back(newfloatval(im));
    return (struct value_t *)pair;
}

/* Exact integer power.  The exponent is validated by the caller; every
 * intermediate multiply/square is checked so oversized results fail instead
 * of wrapping. */
static struct value_t *integer_power(long long base, long long exponent) {
    __int128 result = 1;
    __int128 factor = base;
    long long remaining = exponent;
    while (remaining > 0) {
        if (remaining & 1) {
            result *= factor;
            if (result < LLONG_MIN || result > LLONG_MAX) {
                yyerror("integer overflow");
                return NULL;
            }
        }
        remaining >>= 1;
        if (remaining > 0) {
            factor *= factor;
            if (factor < LLONG_MIN || factor > LLONG_MAX) {
                yyerror("integer overflow");
                return NULL;
            }
        }
    }
    return new_int_checked(result);
}

struct value_t *call_math_builtin(
    int functype, const std::vector<struct value_t *> &args) {
    struct value_t *arg = args.empty() ? NULL : args[0];
    struct value_t *ret = NULL;
    switch (functype) {
        case B_sin:
        case B_cos:
        case B_tan:
        case B_asin:
        case B_acos:
        case B_atan: {
            if (!is_numeric(arg)) {
                yyerror("%s expects a number, got %s",
                        math_builtin_name(functype), typename_of(arg));
                break;
            }
            double value = as_double(arg);
            double result = 0.0;
            if (functype == B_sin) result = std::sin(value);
            else if (functype == B_cos) result = std::cos(value);
            else if (functype == B_tan) result = std::tan(value);
            else if (functype == B_asin) result = std::asin(value);
            else if (functype == B_acos) result = std::acos(value);
            else result = std::atan(value);
            ret = newfloatval(result);
            break;
        }
        case B_math_exp2:
        case B_math_expm1:
        case B_math_log1p:
        case B_math_sinh:
        case B_math_cosh:
        case B_math_tanh:
        case B_math_asinh:
        case B_math_acosh:
        case B_math_atanh:
        case B_math_erf:
        case B_math_erfc:
        case B_math_gamma:
        case B_math_lgamma: {
            if (!is_numeric(arg)) {
                yyerror("%s expects a number, got %s",
                        math_builtin_name(functype), typename_of(arg));
                break;
            }
            double value = as_double(arg);
            double result = 0.0;
            switch (functype) {
                case B_math_exp2: result = std::exp2(value); break;
                case B_math_expm1: result = std::expm1(value); break;
                case B_math_log1p: result = std::log1p(value); break;
                case B_math_sinh: result = std::sinh(value); break;
                case B_math_cosh: result = std::cosh(value); break;
                case B_math_tanh: result = std::tanh(value); break;
                case B_math_asinh: result = std::asinh(value); break;
                case B_math_acosh: result = std::acosh(value); break;
                case B_math_atanh: result = std::atanh(value); break;
                case B_math_erf: result = std::erf(value); break;
                case B_math_erfc: result = std::erfc(value); break;
                case B_math_gamma: result = std::tgamma(value); break;
                default: result = std::lgamma(value); break;
            }
            ret = newfloatval(result);
            break;
        }
        case B_atan2:
        case B_pow:
        case B_hypot:
        case B_math_copysign:
        case B_math_nextafter: {
            if (!is_numeric(args[0]) || !is_numeric(args[1])) {
                yyerror("%s expects two numbers, got %s and %s",
                        math_builtin_name(functype), typename_of(args[0]),
                        typename_of(args[1]));
                break;
            }
            double a = as_double(args[0]);
            double b = as_double(args[1]);
            if (functype == B_atan2) ret = newfloatval(std::atan2(a, b));
            else if (functype == B_pow) ret = newfloatval(std::pow(a, b));
            else if (functype == B_hypot) ret = newfloatval(std::hypot(a, b));
            else if (functype == B_math_copysign)
                ret = newfloatval(std::copysign(a, b));
            else
                ret = newfloatval(std::nextafter(a, b));
            break;
        }
        case B_math_ipow: {
            if (args.size() != 2 || args[0]->type != T_int ||
                args[1]->type != T_int) {
                yyerror("std.math.ipow expects two integers");
                break;
            }
            long long base = ((struct int_value_t *)args[0])->value;
            long long exponent = ((struct int_value_t *)args[1])->value;
            if (exponent < 0) {
                yyerror("std.math.ipow exponent must be non-negative");
                break;
            }
            ret = integer_power(base, exponent);
            break;
        }
        case B_pow_numeric: {
            if (args.size() != 2 || !is_numeric(args[0]) ||
                !is_numeric(args[1])) {
                yyerror("** expects two numbers, got %s and %s",
                        args.size() > 0 ? typename_of(args[0]) : "null",
                        args.size() > 1 ? typename_of(args[1]) : "null");
                break;
            }
            if (args[0]->type == T_int && args[1]->type == T_int) {
                long long exponent = ((struct int_value_t *)args[1])->value;
                if (exponent >= 0) {
                    ret = integer_power(
                        ((struct int_value_t *)args[0])->value, exponent);
                    break;
                }
            }
            double base = as_double(args[0]);
            double exponent = as_double(args[1]);
            if (base == 0.0 && exponent < 0.0) {
                yyerror("division by zero");
                break;
            }
            ret = newfloatval(std::pow(base, exponent));
            break;
        }
        case B_floor:
        case B_ceil:
        case B_round:
        case B_trunc: {
            if (!is_numeric(arg)) {
                yyerror("%s expects a number, got %s",
                        math_builtin_name(functype), typename_of(arg));
                break;
            }
            double value = as_double(arg);
            if (std::isnan(value) || std::isinf(value)) {
                yyerror("%s expects a finite number", math_builtin_name(functype));
                break;
            }
            double result = 0.0;
            if (functype == B_floor) result = std::floor(value);
            else if (functype == B_ceil) result = std::ceil(value);
            else if (functype == B_round) result = std::round(value);
            else result = std::trunc(value);
            if (result < -9223372036854775808.0 ||
                result >= 9223372036854775808.0)
                yyerror("%s result out of integer range",
                        math_builtin_name(functype));
            else
                ret = newintval((long long)result);
            break;
        }
        case B_log2:
        case B_log10: {
            if (!is_numeric(arg)) {
                yyerror("%s expects a number, got %s",
                        math_builtin_name(functype), typename_of(arg));
                break;
            }
            double value = as_double(arg);
            if (value <= 0.0)
                ret = newfloatval(std::nan(""));
            else
                ret = newfloatval(functype == B_log2
                                      ? std::log2(value)
                                      : std::log10(value));
            break;
        }
        case B_math_sign: {
            if (!is_numeric(arg)) {
                yyerror("std.math.sign expects a number, got %s",
                        typename_of(arg));
                break;
            }
            if (arg->type == T_float) {
                double value = ((struct float_value_t *)arg)->value;
                if (std::isnan(value))
                    ret = newfloatval(value);
                else
                    ret = newintval(value < 0.0 ? -1 : (value > 0.0 ? 1 : 0));
            } else {
                long long value = ((struct int_value_t *)arg)->value;
                ret = newintval(value < 0 ? -1 : (value > 0 ? 1 : 0));
            }
            break;
        }
        case B_math_clamp: {
            for (struct value_t *value : args) {
                if (!is_numeric(value)) {
                    yyerror("std.math.clamp expects numbers, got %s",
                            typename_of(value));
                    return NULL;
                }
            }
            if (args[0]->type == T_int && args[1]->type == T_int &&
                args[2]->type == T_int) {
                long long value = ((struct int_value_t *)args[0])->value;
                long long low = ((struct int_value_t *)args[1])->value;
                long long high = ((struct int_value_t *)args[2])->value;
                if (low > high) {
                    yyerror("std.math.clamp lower bound exceeds upper bound");
                    break;
                }
                if (value < low)
                    value = low;
                else if (value > high)
                    value = high;
                ret = newintval(value);
            } else {
                double value = as_double(args[0]);
                double low = as_double(args[1]);
                double high = as_double(args[2]);
                if (low > high) {
                    yyerror("std.math.clamp lower bound exceeds upper bound");
                    break;
                }
                if (value < low)
                    value = low;
                else if (value > high)
                    value = high;
                ret = newfloatval(value);
            }
            break;
        }
        case B_math_fma: {
            if (!is_numeric(args[0]) || !is_numeric(args[1]) ||
                !is_numeric(args[2])) {
                yyerror("std.math.fma expects three numbers, got %s, %s and %s",
                        typename_of(args[0]), typename_of(args[1]),
                        typename_of(args[2]));
                break;
            }
            ret = newfloatval(std::fma(as_double(args[0]),
                                       as_double(args[1]),
                                       as_double(args[2])));
            break;
        }
        case B_math_isqrt: {
            if (arg->type != T_int) {
                yyerror("std.math.isqrt expects an integer, got %s",
                        typename_of(arg));
                break;
            }
            long long value = ((struct int_value_t *)arg)->value;
            if (value < 0) {
                yyerror("std.math.isqrt expects a non-negative integer");
                break;
            }
            long long low = 0;
            long long high = 3037000500LL;
            while (low < high) {
                long long mid = low + (high - low + 1) / 2;
                if ((__int128)mid * mid <= (__int128)value)
                    low = mid;
                else
                    high = mid - 1;
            }
            ret = newintval(low);
            break;
        }
        case B_complex_exp:
        case B_complex_log:
        case B_complex_sqrt:
        case B_complex_sin:
        case B_complex_cos:
        case B_complex_tan:
        case B_complex_sinh:
        case B_complex_cosh:
        case B_complex_tanh: {
            if (!is_numeric(args[0]) || !is_numeric(args[1])) {
                yyerror("%s expects two numbers, got %s and %s",
                        math_builtin_name(functype), typename_of(args[0]),
                        typename_of(args[1]));
                break;
            }
            std::complex<double> value(as_double(args[0]), as_double(args[1]));
            std::complex<double> result;
            switch (functype) {
                case B_complex_exp: result = std::exp(value); break;
                case B_complex_log: result = std::log(value); break;
                case B_complex_sqrt: result = std::sqrt(value); break;
                case B_complex_sin: result = std::sin(value); break;
                case B_complex_cos: result = std::cos(value); break;
                case B_complex_tan: result = std::tan(value); break;
                case B_complex_sinh: result = std::sinh(value); break;
                case B_complex_cosh: result = std::cosh(value); break;
                default: result = std::tanh(value); break;
            }
            ret = complex_pair_result(result.real(), result.imag());
            break;
        }
        case B_complex_pow: {
            if (!is_numeric(args[0]) || !is_numeric(args[1]) ||
                !is_numeric(args[2]) || !is_numeric(args[3])) {
                yyerror("std._complex.pow expects four numbers");
                break;
            }
            std::complex<double> left(as_double(args[0]), as_double(args[1]));
            std::complex<double> right(as_double(args[2]), as_double(args[3]));
            std::complex<double> result = std::pow(left, right);
            ret = complex_pair_result(result.real(), result.imag());
            break;
        }
        case B_math_fmod: {
            if (!is_numeric(args[0]) || !is_numeric(args[1])) {
                yyerror("std.math.fmod expects numbers, got %s and %s",
                        typename_of(args[0]), typename_of(args[1]));
                break;
            }
            ret = newfloatval(
                std::fmod(as_double(args[0]), as_double(args[1])));
            break;
        }
        case B_math_mod: {
            if (!is_numeric(args[0]) || !is_numeric(args[1])) {
                yyerror("std.math.mod expects numbers, got %s and %s",
                        typename_of(args[0]), typename_of(args[1]));
                break;
            }
            if (args[0]->type == T_int && args[1]->type == T_int) {
                long long left = ((struct int_value_t *)args[0])->value;
                long long right = ((struct int_value_t *)args[1])->value;
                if (right == 0) {
                    yyerror("modulo by zero");
                    break;
                }
                long long value = left % right;
                if (value != 0 && ((value < 0) != (right < 0)))
                    value += right;
                ret = newintval(value);
            } else {
                double left = as_double(args[0]);
                double right = as_double(args[1]);
                double value = std::fmod(left, right);
                if (value != 0.0 && ((value < 0.0) != (right < 0.0)))
                    value += right;
                ret = newfloatval(value);
            }
            break;
        }
        case B_math_is_nan:
        case B_math_is_inf:
        case B_math_is_finite: {
            if (!is_numeric(arg)) {
                yyerror("%s expects a number, got %s",
                        math_builtin_name(functype), typename_of(arg));
                break;
            }
            double value = as_double(arg);
            if (functype == B_math_is_nan)
                ret = newboolval(std::isnan(value));
            else if (functype == B_math_is_inf)
                ret = newboolval(std::isinf(value));
            else
                ret = newboolval(std::isfinite(value));
            break;
        }
        case B_math_cbrt: {
            if (!is_numeric(arg)) {
                yyerror("std.math.cbrt expects a number, got %s",
                        typename_of(arg));
                break;
            }
            ret = newfloatval(std::cbrt(as_double(arg)));
            break;
        }
        case B_math_gcd:
        case B_math_lcm: {
            if (args[0]->type != T_int || args[1]->type != T_int) {
                yyerror("%s expects integers, got %s and %s",
                        math_builtin_name(functype),
                        typename_of(args[0]), typename_of(args[1]));
                break;
            }
            __int128 left = ((struct int_value_t *)args[0])->value;
            __int128 right = ((struct int_value_t *)args[1])->value;
            if (left < 0)
                left = -left;
            if (right < 0)
                right = -right;
            __int128 a = left;
            __int128 b = right;
            while (b != 0) {
                __int128 next = a % b;
                a = b;
                b = next;
            }
            if (functype == B_math_gcd) {
                ret = new_int_checked(a);
            } else if (left == 0 || right == 0) {
                ret = newintval(0);
            } else {
                ret = new_int_checked((left / a) * right);
            }
            break;
        }
        case B_math_degrees: {
            if (!is_numeric(arg)) {
                yyerror("std.math.degrees expects a number, got %s",
                        typename_of(arg));
                break;
            }
            ret = newfloatval(
                as_double(arg) * (180.0 / 3.14159265358979323846));
            break;
        }
        case B_math_radians: {
            if (!is_numeric(arg)) {
                yyerror("std.math.radians expects a number, got %s",
                        typename_of(arg));
                break;
            }
            ret = newfloatval(
                as_double(arg) * (3.14159265358979323846 / 180.0));
            break;
        }
        case B_min:
        case B_max: {
            const char *name = math_builtin_name(functype);
            bool all_int = true;
            bool all_numeric = true;
            bool all_comparable = true;
            const struct value_t *bad = NULL;
            for (const struct value_t *value : args) {
                if (is_numeric(value)) {
                    all_comparable = false;
                    if (value->type != T_int)
                        all_int = false;
                    continue;
                }
                all_numeric = false;
                if (!bad)
                    bad = value;
                if (value_has_op_cmp(value))
                    continue;
                all_comparable = false;
            }
            if (!all_numeric && !all_comparable) {
                yyerror("%s expects numbers, or Comparable values, got %s",
                        name, typename_of(bad));
                return NULL;
            }
            if (all_numeric) {
                if (all_int) {
                    long long best = ((struct int_value_t *)args[0])->value;
                    for (size_t i = 1; i < args.size(); ++i) {
                        long long value =
                            ((struct int_value_t *)args[i])->value;
                        if ((functype == B_min && value < best) ||
                            (functype == B_max && value > best))
                            best = value;
                    }
                    ret = newintval(best);
                } else {
                    double best = as_double(args[0]);
                    for (size_t i = 1; i < args.size(); ++i) {
                        double value = as_double(args[i]);
                        if ((functype == B_min && value < best) ||
                            (functype == B_max && value > best))
                            best = value;
                    }
                    ret = newfloatval(best);
                }
            } else {
                size_t best = 0;
                for (size_t i = 1; i < args.size(); ++i) {
                    long long order = 0;
                    if (!compare_with_op_cmp(args[best], args[i], order,
                                             name))
                        return NULL;
                    if ((functype == B_min && order > 0) ||
                        (functype == B_max && order < 0))
                        best = i;
                }
                ret = dupval(args[best]);
            }
            break;
        }

        case B_sqrt:
        case B_exp:
        case B_log:
            if (!is_numeric(arg)) {
                yyerror("math function expects a number, got %s", typename_of(arg));
                break;
            }
            if (functype == B_sqrt) {
                double value = as_double(arg);
                ret = newfloatval(value < 0.0 ? std::nan("")
                                             : std::sqrt(value));
            } else if (functype == B_exp) {
                ret = newfloatval(std::exp(as_double(arg)));
            } else {
                double value = as_double(arg);
                ret = newfloatval(value <= 0.0 ? std::nan("")
                                              : std::log(value));
            }
            break;
        case B_abs:
            if (arg->type == T_int) {
                long long n = ((struct int_value_t *)arg)->value;
                ret = new_int_checked(n < 0 ? -(__int128)n : (__int128)n);
            } else if (arg->type == T_float) {
                ret = newfloatval(std::fabs(((struct float_value_t *)arg)->value));
            } else {
                yyerror("abs expects a number, got %s", typename_of(arg));
            }
            break;

        default:
            yyerror("unknown built-in function %d", functype);
            break;
    }
    return ret;
}
