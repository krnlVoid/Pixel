#include "../include/Dezimal.hpp"

#include <cmath>
#include <cstdio>
#include <limits>
#include <stdexcept>

namespace {

int fail(const char* what) {
    std::printf("FAIL: %s\n", what);
    return 1;
}

bool near(const Dezimal& value, double expected, double tolerance) {
    return std::abs(value.toDouble() - expected) <= tolerance;
}

} // namespace

int main() {
    // ---- Construction and formatting ------------------------------------

    if (Dezimal("0.5").toString() != "0.5")
        return fail("string construction lost a digit");

    if (Dezimal(-3).toString() != "-3")
        return fail("negative integer construction failed");

    if (Dezimal(-0.25f).toString() != "-0.25")
        return fail("float construction failed");

    if (Dezimal("1e-3").toString() != "0.001")
        return fail("scientific notation was not parsed");

    if (Dezimal("2.50").toString() != "2.5")
        return fail("normalisation did not strip trailing zeros");

    if (Dezimal("2.5").toString(4) != "2.5000" ||
        Dezimal(2).toString(2) != "2.00")
        return fail("forced decimals are wrong");

    if (Dezimal("0.1") + Dezimal("0.2") != Dezimal("0.3"))
        return fail("decimal addition is not exact");

    if (Dezimal("1.2") - Dezimal("0.02") != Dezimal("1.18"))
        return fail("decimal subtraction lost precision");

    if (Dezimal("1.5") * Dezimal("2") != Dezimal(3))
        return fail("decimal multiplication failed");

    // ---- Comparison across scales ---------------------------------------

    if (!(Dezimal("0.5") > Dezimal(0)) ||
        Dezimal("0.5") < Dezimal(0) ||
        !(Dezimal("0.05") < Dezimal("0.1")) ||
        Dezimal("0.1") != Dezimal("0.10"))
        return fail("comparison across scales is wrong");

    if (!(1 + Dezimal("0.5") == Dezimal("1.5")) ||
        !(2 * Dezimal("0.25") == Dezimal("0.5")))
        return fail("mixed arithmetic with plain numbers failed");

    // ---- Rounding --------------------------------------------------------

    if (floor(Dezimal("-1.2")) != Dezimal(-2) ||
        ceil(Dezimal("-1.2")) != Dezimal(-1) ||
        trunc(Dezimal("-1.9")) != Dezimal(-1) ||
        round(Dezimal("1.5")) != Dezimal(2) ||
        abs(Dezimal("-4")) != Dezimal(4))
        return fail("rounding helpers are wrong");

    // ---- Division, roots and trigonometry --------------------------------

    if (!near(Dezimal(1) / Dezimal(3), 1.0 / 3.0, 1e-12))
        return fail("division precision is too low");

    Dezimal::setPrecision(8);
    const int reducedScale = (Dezimal(1) / Dezimal(3)).scale();
    Dezimal::setPrecision(Dezimal::DEFAULT_PRECISION);
    if (reducedScale < 8 || reducedScale >= 32)
        return fail("setPrecision() did not change the division scale");

    if (!near(sqrt(Dezimal(2)), std::sqrt(2.0), 1e-12) ||
        !near(hypot(Dezimal(3), Dezimal(4)), 5.0, 1e-12))
        return fail("sqrt/hypot are wrong");

    if (!near(sin(HALF_PI), 1.0, 1e-12) ||
        !near(cos(PI), -1.0, 1e-12) ||
        !near(sin(Dezimal(-18) * DEG_TO_RAD),
              std::sin(-18.0 * 3.14159265358979323846 / 180.0),
              1e-12))
        return fail("sin/cos are wrong");

    if (!near(PI, 3.14159265358979323846, 1e-15) ||
        !near(TWO_PI, 6.28318530717958647692, 1e-12))
        return fail("PI constants are wrong");

    // ---- Conversion ------------------------------------------------------

    if (Dezimal("7.9").toInt() != 7 ||
        Dezimal("-3.2").toUnsigned() != 0u ||
        Dezimal("42.5").toUnsigned() != 42u)
        return fail("integer conversions are wrong");

    const Dezimal compatible = 3;
    const float asFloat = compatible;
    if (std::abs(asFloat - 3.0f) > 0.0001f)
        return fail("implicit float compatibility is broken");

    // ---- Error handling --------------------------------------------------

    bool threw = false;
    try {
        (void)(Dezimal(1) / Dezimal(0));
    } catch (const std::domain_error&) {
        threw = true;
    }
    if (!threw)
        return fail("division by zero did not throw");

    threw = false;
    try {
        (void)Dezimal("1.2.3");
    } catch (const std::invalid_argument&) {
        threw = true;
    }
    if (!threw)
        return fail("malformed input did not throw");

    threw = false;
    try {
        (void)Dezimal(std::numeric_limits<float>::quiet_NaN());
    } catch (const std::invalid_argument&) {
        threw = true;
    }
    if (!threw)
        return fail("NaN float did not throw");

    std::puts("OK");
    return 0;
}
