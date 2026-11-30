#pragma once

/*
 *     /////////  /////////    //\\        ///////
 *     //            //       //  \\      //
 *     /////////     //      //    \\     ///////
 *     //            //     ////////\\          //
 *     /////////     //    //        \\   ///////
 */

// include
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <limits>
#include <ostream>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

// ---------------------------------------------------------------------------
// Dezimal
//
// Exact decimal arithmetic backed by decimal strings. No binary floating point
// is used for the arithmetic itself; double is only used at the very edge when
// a value has to be handed to an external API (SDL, FreeType, raster target).
// ---------------------------------------------------------------------------

class Dezimal {
public:
    static constexpr int DEFAULT_PRECISION = 32;

private:
    bool neg_ = false;
    std::string digits_ = "0"; // unsigned digits, no leading zeros except "0"
    int scale_ = 0;            // number of fractional digits

    inline static int precision_ = DEFAULT_PRECISION;

    // ---- Helpers ----------------------------------------------------------

    static std::string stripLeadingZeros(const std::string& s) {
        std::size_t i = 0;
        while (i + 1 < s.size() && s[i] == '0')
            ++i;
        return s.substr(i);
    }

    static int cmpAbs(const std::string& a, const std::string& b) {
        if (a.size() != b.size())
            return a.size() < b.size() ? -1 : 1;

        return a.compare(b);
    }

    static std::string addAbs(std::string a, std::string b) {
        if (a.size() < b.size())
            std::swap(a, b);

        int carry = 0;
        std::string result;
        result.reserve(a.size() + 1);

        for (int i = static_cast<int>(a.size()) - 1,
                 j = static_cast<int>(b.size()) - 1;
             i >= 0 || j >= 0 || carry;
             --i, --j) {
            const int sum = carry +
                (i >= 0 ? a[static_cast<std::size_t>(i)] - '0' : 0) +
                (j >= 0 ? b[static_cast<std::size_t>(j)] - '0' : 0);

            result.push_back(static_cast<char>('0' + sum % 10));
            carry = sum / 10;
        }

        std::reverse(result.begin(), result.end());
        return stripLeadingZeros(result);
    }

    static std::string subAbs(const std::string& a, const std::string& b) {
        // Requires |a| >= |b|.
        std::string result;
        result.reserve(a.size());

        int borrow = 0;
        for (int i = static_cast<int>(a.size()) - 1,
                 j = static_cast<int>(b.size()) - 1;
             i >= 0;
             --i, --j) {
            int digit = (a[static_cast<std::size_t>(i)] - '0') - borrow -
                (j >= 0 ? b[static_cast<std::size_t>(j)] - '0' : 0);

            if (digit < 0) {
                digit += 10;
                borrow = 1;
            } else {
                borrow = 0;
            }

            result.push_back(static_cast<char>('0' + digit));
        }

        std::reverse(result.begin(), result.end());
        return stripLeadingZeros(result);
    }

    static std::string mulAbs(const std::string& a, const std::string& b) {
        if (a == "0" || b == "0")
            return "0";

        std::vector<int> result(a.size() + b.size(), 0);

        for (int i = static_cast<int>(a.size()) - 1; i >= 0; --i) {
            for (int j = static_cast<int>(b.size()) - 1; j >= 0; --j) {
                const int product =
                    (a[static_cast<std::size_t>(i)] - '0') *
                    (b[static_cast<std::size_t>(j)] - '0');

                const std::size_t high =
                    static_cast<std::size_t>(i + j);
                const std::size_t low = high + 1;

                const int sum = product + result[low];
                result[low] = sum % 10;
                result[high] += sum / 10;
            }
        }

        std::string out;
        for (int digit : result) {
            if (!(out.empty() && digit == 0))
                out.push_back(static_cast<char>('0' + digit));
        }

        return out.empty() ? "0" : out;
    }

    static std::string divDigit(std::string remainder,
                                const std::string& divisor,
                                int& quotientDigit) {
        remainder = stripLeadingZeros(remainder);

        quotientDigit = 0;
        while (cmpAbs(remainder, divisor) >= 0) {
            remainder = subAbs(remainder, divisor);
            ++quotientDigit;
        }

        return remainder;
    }

public:
    // ---- Construction -----------------------------------------------------

    Dezimal() = default;

    explicit Dezimal(const char* s) { fromString(s); }
    explicit Dezimal(const std::string& s) { fromString(s); }
    explicit Dezimal(std::string&& s) { fromString(std::move(s)); }

    template <
        typename T,
        std::enable_if_t<
            std::is_arithmetic_v<T> && !std::is_same_v<T, bool>,
            int
        > = 0
    >
    Dezimal(T value) {
        if constexpr (std::is_integral_v<T>) {
            if (value < 0) {
                neg_ = true;
                using U = std::make_unsigned_t<T>;
                const U magnitude =
                    static_cast<U>(-(value + 1)) + 1;
                digits_ = std::to_string(magnitude);
            } else {
                digits_ = std::to_string(value);
            }
            scale_ = 0;
        } else {
            const double floating = static_cast<double>(value);

            if (!std::isfinite(floating))
                throw std::invalid_argument(
                    "Dezimal: not a finite number"
                );

            char buffer[64];
            const auto converted = std::to_chars(
                buffer, buffer + sizeof(buffer), floating
            );

            if (converted.ec == std::errc()) {
                fromString(
                    std::string(buffer, converted.ptr)
                );
            } else {
                fromString(std::to_string(floating));
            }
        }

        normalize();
    }

    // ---- Precision --------------------------------------------------------

    static void setPrecision(int digits) {
        precision_ = std::max(1, digits);
    }

    static int precision() { return precision_; }

    static Dezimal powerOfTen(int exponent) {
        Dezimal result;

        if (exponent >= 0) {
            result.digits_ = "1";
            result.digits_.append(
                static_cast<std::size_t>(exponent), '0'
            );
        } else {
            result.digits_ = "1";
            result.scale_ = -exponent;
        }

        return result;
    }

    static Dezimal epsilon() {
        return powerOfTen(-precision_);
    }

    // ---- Parsing ----------------------------------------------------------

    void fromString(const std::string& input) {
        const std::size_t first =
            input.find_first_not_of(" \t\n\r");

        if (first == std::string::npos)
            throw std::invalid_argument("Invalid decimal number");

        const std::size_t last =
            input.find_last_not_of(" \t\n\r");

        const std::string s =
            input.substr(first, last - first + 1);

        std::size_t pos = 0;
        bool negative = false;

        if (s[pos] == '+' || s[pos] == '-') {
            negative = s[pos] == '-';
            ++pos;
        }

        if (pos >= s.size())
            throw std::invalid_argument("Invalid decimal number");

        const std::size_t exponentPos = s.find_first_of("eE", pos);

        const std::string mantissa = s.substr(
            pos,
            exponentPos == std::string::npos
                ? std::string::npos
                : exponentPos - pos
        );

        int exponent = 0;

        if (exponentPos != std::string::npos) {
            const std::string exponentText = s.substr(exponentPos + 1);

            if (exponentText.empty())
                throw std::invalid_argument("Invalid decimal number");

            try {
                std::size_t used = 0;
                exponent = std::stoi(exponentText, &used);

                if (used != exponentText.size())
                    throw std::invalid_argument("Invalid decimal number");
            } catch (const std::exception&) {
                throw std::invalid_argument("Invalid decimal number");
            }
        }

        const std::size_t dot = mantissa.find('.');

        if (dot != std::string::npos &&
            mantissa.find('.', dot + 1) != std::string::npos)
            throw std::invalid_argument("Invalid decimal number");

        const std::string integerPart = dot == std::string::npos
            ? mantissa
            : mantissa.substr(0, dot);
        const std::string fractionPart = dot == std::string::npos
            ? ""
            : mantissa.substr(dot + 1);

        if (integerPart.empty() && fractionPart.empty())
            throw std::invalid_argument("Invalid decimal number");

        const std::string digits = integerPart + fractionPart;

        if (!std::all_of(
                digits.begin(), digits.end(),
                [](unsigned char ch) {
                    return ch >= '0' && ch <= '9';
                })) {
            throw std::invalid_argument("Invalid decimal number");
        }

        int scale = static_cast<int>(fractionPart.size()) - exponent;

        std::string stored = digits;
        if (scale < 0) {
            stored.append(static_cast<std::size_t>(-scale), '0');
            scale = 0;
        }

        neg_ = negative;
        digits_ = stripLeadingZeros(stored);
        scale_ = scale;
        normalize();
    }

    // ---- Normalisation ----------------------------------------------------

    void normalize() {
        while (scale_ > 0 && digits_.back() == '0') {
            digits_.pop_back();
            --scale_;
        }

        if (digits_.empty() || digits_ == "0") {
            digits_ = "0";
            scale_ = 0;
            neg_ = false;
        }
    }

    // ---- Inspection -------------------------------------------------------

    bool isZero() const { return digits_ == "0"; }
    bool isNegative() const { return neg_; }
    bool negative() const { return neg_; }
    bool finite() const { return true; }
    int scale() const { return scale_; }

    std::string toString(int forceDecimals = -1) const {
        std::string out = neg_ ? "-" : "";

        if (scale_ == 0) {
            out += digits_;

            if (forceDecimals > 0) {
                out += '.';
                out.append(
                    static_cast<std::size_t>(forceDecimals), '0'
                );
            }

            return out;
        }

        std::string digits = digits_;
        while (static_cast<int>(digits.size()) <= scale_)
            digits.insert(digits.begin(), '0');

        const std::size_t split = digits.size() -
            static_cast<std::size_t>(scale_);

        std::string integerPart = digits.substr(0, split);
        std::string fractionPart = digits.substr(split);

        if (forceDecimals >= 0) {
            if (forceDecimals == 0)
                return out + integerPart;

            while (static_cast<int>(fractionPart.size()) < forceDecimals)
                fractionPart.push_back('0');

            fractionPart.resize(static_cast<std::size_t>(forceDecimals));
        }

        return out + integerPart + '.' + fractionPart;
    }

    // ---- Conversion at the API boundary -----------------------------------

    // A finite Dezimal can still be outside the range of the target C++ type.
    // Clamp at this boundary instead of throwing: callers such as the polygon
    // rasteriser already drop non-finite/out-of-range coordinates, so one
    // extreme value must not abort an otherwise valid draw.
    double toDouble() const {
        try {
            return std::stod(toString());
        } catch (const std::out_of_range&) {
            const double limit = std::numeric_limits<double>::max();
            return neg_ ? -limit : limit;
        }
    }

    float toFloat() const {
        try {
            return std::stof(toString());
        } catch (const std::out_of_range&) {
            const float limit = std::numeric_limits<float>::max();
            return neg_ ? -limit : limit;
        }
    }

    long long toLongLong() const {
        const std::string text = toString();
        const std::size_t dot = text.find('.');
        try {
            return std::stoll(
                dot == std::string::npos ? text : text.substr(0, dot)
            );
        } catch (const std::out_of_range&) {
            return neg_
                ? std::numeric_limits<long long>::min()
                : std::numeric_limits<long long>::max();
        }
    }

    int toInt() const {
        return static_cast<int>(std::clamp(
            toLongLong(),
            static_cast<long long>(std::numeric_limits<int>::min()),
            static_cast<long long>(std::numeric_limits<int>::max())
        ));
    }

    unsigned int toUnsigned() const {
        return static_cast<unsigned int>(std::clamp(
            toLongLong(),
            0LL,
            static_cast<long long>(std::numeric_limits<unsigned int>::max())
        ));
    }

    operator double() const { return toDouble(); }

    // ---- Comparison -------------------------------------------------------

    friend bool operator==(const Dezimal& a, const Dezimal& b) {
        if (a.neg_ != b.neg_)
            return false;

        if (a.scale_ == b.scale_)
            return a.digits_ == b.digits_;

        const int scale = std::max(a.scale_, b.scale_);

        std::string left = a.digits_;
        std::string right = b.digits_;

        left.append(
            static_cast<std::size_t>(scale - a.scale_), '0'
        );
        right.append(
            static_cast<std::size_t>(scale - b.scale_), '0'
        );

        return stripLeadingZeros(left) == stripLeadingZeros(right);
    }

    friend bool operator!=(const Dezimal& a, const Dezimal& b) {
        return !(a == b);
    }

    friend bool operator<(const Dezimal& a, const Dezimal& b) {
        if (a.neg_ != b.neg_)
            return a.neg_ && !b.neg_;

        if (a.isZero() && b.isZero())
            return false;

        const int scale = std::max(a.scale_, b.scale_);

        std::string left = a.digits_;
        std::string right = b.digits_;

        left.append(
            static_cast<std::size_t>(scale - a.scale_), '0'
        );
        right.append(
            static_cast<std::size_t>(scale - b.scale_), '0'
        );

        left = stripLeadingZeros(left);
        right = stripLeadingZeros(right);

        const int comparison = cmpAbs(left, right);
        if (comparison == 0)
            return false;

        return a.neg_ ? comparison > 0 : comparison < 0;
    }

    friend bool operator>(const Dezimal& a, const Dezimal& b) {
        return b < a;
    }

    friend bool operator<=(const Dezimal& a, const Dezimal& b) {
        return !(b < a);
    }

    friend bool operator>=(const Dezimal& a, const Dezimal& b) {
        return !(a < b);
    }

    // ---- Arithmetic -------------------------------------------------------

    Dezimal operator+() const { return *this; }

    Dezimal operator-() const {
        Dezimal result = *this;

        if (!result.isZero())
            result.neg_ = !result.neg_;

        return result;
    }

    Dezimal operator+(const Dezimal& other) const {
        const int scale = std::max(scale_, other.scale_);

        std::string left = digits_;
        std::string right = other.digits_;

        left.append(
            static_cast<std::size_t>(scale - scale_), '0'
        );
        right.append(
            static_cast<std::size_t>(scale - other.scale_), '0'
        );

        left = stripLeadingZeros(left);
        right = stripLeadingZeros(right);

        Dezimal result;
        result.scale_ = scale;

        if (neg_ == other.neg_) {
            result.digits_ = addAbs(left, right);
            result.neg_ = neg_;
        } else {
            const int comparison = cmpAbs(left, right);

            if (comparison == 0) {
                result.digits_ = "0";
                result.neg_ = false;
            } else if (comparison > 0) {
                result.digits_ = subAbs(left, right);
                result.neg_ = neg_;
            } else {
                result.digits_ = subAbs(right, left);
                result.neg_ = other.neg_;
            }
        }

        result.normalize();
        return result;
    }

    Dezimal operator-(const Dezimal& other) const {
        return *this + (-other);
    }

    Dezimal operator*(const Dezimal& other) const {
        Dezimal result;
        result.neg_ = neg_ != other.neg_;
        result.digits_ = mulAbs(digits_, other.digits_);
        result.scale_ = scale_ + other.scale_;
        result.normalize();
        return result;
    }

    Dezimal operator/(const Dezimal& other) const {
        if (other.isZero())
            throw std::domain_error("Division durch Null");

        int numeratorScale = scale_;
        int denominatorScale = other.scale_;

        std::string numerator = digits_;
        std::string denominator = other.digits_;

        const int commonScale =
            std::max(numeratorScale, denominatorScale);

        numerator.append(
            static_cast<std::size_t>(commonScale - numeratorScale), '0'
        );
        denominator.append(
            static_cast<std::size_t>(commonScale - denominatorScale), '0'
        );

        std::string quotient;
        std::string remainder;

        for (char digit : numerator) {
            remainder.push_back(digit);
            int quotientDigit = 0;
            remainder = divDigit(remainder, denominator, quotientDigit);
            quotient.push_back(
                static_cast<char>('0' + quotientDigit)
            );
        }

        quotient = stripLeadingZeros(quotient);

        const int extra = precision_ + 4;
        int fractionalDigits = 0;

        for (int i = 0; i < extra; ++i) {
            remainder.push_back('0');
            remainder = stripLeadingZeros(remainder);

            if (remainder == "0")
                break;

            int quotientDigit = 0;
            remainder = divDigit(remainder, denominator, quotientDigit);
            quotient.push_back(
                static_cast<char>('0' + quotientDigit)
            );
            ++fractionalDigits;
        }

        quotient = stripLeadingZeros(quotient);

        Dezimal result;
        result.neg_ = neg_ != other.neg_;
        result.digits_ = quotient;
        result.scale_ = fractionalDigits;
        result.normalize();
        return result;
    }

    Dezimal& operator+=(const Dezimal& other) {
        return *this = *this + other;
    }

    Dezimal& operator-=(const Dezimal& other) {
        return *this = *this - other;
    }

    Dezimal& operator*=(const Dezimal& other) {
        return *this = *this * other;
    }

    Dezimal& operator/=(const Dezimal& other) {
        return *this = *this / other;
    }

    friend std::ostream& operator<<(
        std::ostream& stream, const Dezimal& value
    ) {
        return stream << value.toString();
    }
};

// ---------------------------------------------------------------------------
// Constants
// ---------------------------------------------------------------------------

inline const Dezimal PI(
    "3.141592653589793238462643383279502884197169399375105820974944"
);
inline const Dezimal TWO_PI = Dezimal(2) * PI;
inline const Dezimal HALF_PI = PI / Dezimal(2);
inline const Dezimal DEG_TO_RAD = PI / Dezimal(180);
inline const Dezimal RAD_TO_DEG = Dezimal(180) / PI;
inline const Dezimal EPSILON = Dezimal::powerOfTen(-8);

// ---------------------------------------------------------------------------
// Mixed arithmetic with plain numbers
// ---------------------------------------------------------------------------

template <typename T, std::enable_if_t<
    std::is_arithmetic_v<T> && !std::is_same_v<T, bool>, int> = 0>
Dezimal operator+(T left, const Dezimal& right) {
    return Dezimal(left) + right;
}

template <typename T, std::enable_if_t<
    std::is_arithmetic_v<T> && !std::is_same_v<T, bool>, int> = 0>
Dezimal operator-(T left, const Dezimal& right) {
    return Dezimal(left) - right;
}

template <typename T, std::enable_if_t<
    std::is_arithmetic_v<T> && !std::is_same_v<T, bool>, int> = 0>
Dezimal operator*(T left, const Dezimal& right) {
    return Dezimal(left) * right;
}

template <typename T, std::enable_if_t<
    std::is_arithmetic_v<T> && !std::is_same_v<T, bool>, int> = 0>
Dezimal operator/(T left, const Dezimal& right) {
    return Dezimal(left) / right;
}

template <typename T, std::enable_if_t<
    std::is_arithmetic_v<T> && !std::is_same_v<T, bool>, int> = 0>
bool operator==(T left, const Dezimal& right) {
    return Dezimal(left) == right;
}

template <typename T, std::enable_if_t<
    std::is_arithmetic_v<T> && !std::is_same_v<T, bool>, int> = 0>
bool operator!=(T left, const Dezimal& right) {
    return !(Dezimal(left) == right);
}

template <typename T, std::enable_if_t<
    std::is_arithmetic_v<T> && !std::is_same_v<T, bool>, int> = 0>
bool operator<(T left, const Dezimal& right) {
    return Dezimal(left) < right;
}

template <typename T, std::enable_if_t<
    std::is_arithmetic_v<T> && !std::is_same_v<T, bool>, int> = 0>
bool operator>(T left, const Dezimal& right) {
    return right < Dezimal(left);
}

template <typename T, std::enable_if_t<
    std::is_arithmetic_v<T> && !std::is_same_v<T, bool>, int> = 0>
bool operator<=(T left, const Dezimal& right) {
    return !(right < Dezimal(left));
}

template <typename T, std::enable_if_t<
    std::is_arithmetic_v<T> && !std::is_same_v<T, bool>, int> = 0>
bool operator>=(T left, const Dezimal& right) {
    return !(Dezimal(left) < right);
}

template <typename T, std::enable_if_t<
    std::is_arithmetic_v<T> && !std::is_same_v<T, bool>, int> = 0>
Dezimal operator+(const Dezimal& left, T right) {
    return left + Dezimal(right);
}

template <typename T, std::enable_if_t<
    std::is_arithmetic_v<T> && !std::is_same_v<T, bool>, int> = 0>
Dezimal operator-(const Dezimal& left, T right) {
    return left - Dezimal(right);
}

template <typename T, std::enable_if_t<
    std::is_arithmetic_v<T> && !std::is_same_v<T, bool>, int> = 0>
Dezimal operator*(const Dezimal& left, T right) {
    return left * Dezimal(right);
}

template <typename T, std::enable_if_t<
    std::is_arithmetic_v<T> && !std::is_same_v<T, bool>, int> = 0>
Dezimal operator/(const Dezimal& left, T right) {
    return left / Dezimal(right);
}

template <typename T, std::enable_if_t<
    std::is_arithmetic_v<T> && !std::is_same_v<T, bool>, int> = 0>
bool operator==(const Dezimal& left, T right) {
    return left == Dezimal(right);
}

template <typename T, std::enable_if_t<
    std::is_arithmetic_v<T> && !std::is_same_v<T, bool>, int> = 0>
bool operator!=(const Dezimal& left, T right) {
    return !(left == Dezimal(right));
}

template <typename T, std::enable_if_t<
    std::is_arithmetic_v<T> && !std::is_same_v<T, bool>, int> = 0>
bool operator<(const Dezimal& left, T right) {
    return left < Dezimal(right);
}

template <typename T, std::enable_if_t<
    std::is_arithmetic_v<T> && !std::is_same_v<T, bool>, int> = 0>
bool operator>(const Dezimal& left, T right) {
    return Dezimal(right) < left;
}

template <typename T, std::enable_if_t<
    std::is_arithmetic_v<T> && !std::is_same_v<T, bool>, int> = 0>
bool operator<=(const Dezimal& left, T right) {
    return !(Dezimal(right) < left);
}

template <typename T, std::enable_if_t<
    std::is_arithmetic_v<T> && !std::is_same_v<T, bool>, int> = 0>
bool operator>=(const Dezimal& left, T right) {
    return !(left < Dezimal(right));
}

// ---------------------------------------------------------------------------
// Decimal math helpers
// ---------------------------------------------------------------------------

inline Dezimal abs(const Dezimal& value) {
    return value.isNegative() ? -value : value;
}

inline Dezimal trunc(const Dezimal& value) {
    const std::string text = value.toString();
    const std::size_t dot = text.find('.');
    return Dezimal(
        dot == std::string::npos ? text : text.substr(0, dot)
    );
}

inline Dezimal floor(const Dezimal& value) {
    const Dezimal integer = trunc(value);

    if (value.isNegative() && value != integer)
        return integer - 1;

    return integer;
}

inline Dezimal ceil(const Dezimal& value) {
    const Dezimal integer = trunc(value);

    if (!value.isNegative() && value != integer)
        return integer + 1;

    return integer;
}

inline Dezimal round(const Dezimal& value) {
    return floor(value + Dezimal("0.5"));
}

inline Dezimal powInt(Dezimal base, unsigned int exponent) {
    Dezimal result(1);

    while (exponent != 0) {
        if (exponent & 1u)
            result *= base;

        base *= base;
        exponent >>= 1;
    }

    return result;
}

inline Dezimal sqrt(const Dezimal& value) {
    if (value.isNegative())
        throw std::domain_error("sqrt of a negative value");

    if (value.isZero())
        return Dezimal(0);

    // Decimal exponent of the value: value ~= m * 10^exponent, 1 <= m < 10.
    int exponent = 0;
    const std::string text = value.toString();
    const std::size_t dot = text.find('.');
    const std::string integerPart = dot == std::string::npos
        ? text
        : text.substr(0, dot);

    const std::size_t firstDigit =
        integerPart.find_first_not_of("-0");

    if (firstDigit != std::string::npos) {
        exponent = static_cast<int>(
            integerPart.size() - firstDigit - 1
        );
    } else if (dot != std::string::npos) {
        const std::string fractionPart = text.substr(dot + 1);
        const std::size_t nonzero =
            fractionPart.find_first_not_of('0');

        if (nonzero != std::string::npos)
            exponent = -static_cast<int>(nonzero) - 1;
    }

    Dezimal estimate =
        Dezimal::powerOfTen(exponent / 2);

    if (estimate.isZero())
        estimate = Dezimal(1);

    for (int i = 0; i < 96; ++i) {
        const Dezimal next =
            (estimate + value / estimate) / Dezimal(2);

        if (next == estimate)
            break;

        estimate = next;
    }

    return estimate;
}

inline Dezimal hypot(const Dezimal& a, const Dezimal& b) {
    return sqrt(a * a + b * b);
}

inline Dezimal reduceAngle(const Dezimal& angle) {
    const Dezimal turns = trunc(angle / TWO_PI);
    return angle - turns * TWO_PI;
}

inline Dezimal sin(const Dezimal& angle) {
    const Dezimal reduced = reduceAngle(angle);
    const Dezimal squared = reduced * reduced;
    const Dezimal limit = Dezimal::epsilon();

    Dezimal term = reduced;
    Dezimal sum = reduced;

    for (unsigned int n = 1; n < 96; ++n) {
        const unsigned int denominator =
            2u * n * (2u * n + 1u);

        term = term * squared / Dezimal(denominator);

        if (n % 2u == 1u)
            sum -= term;
        else
            sum += term;

        if (abs(term) < limit)
            break;
    }

    return sum;
}

inline Dezimal cos(const Dezimal& angle) {
    const Dezimal reduced = reduceAngle(angle);
    const Dezimal squared = reduced * reduced;
    const Dezimal limit = Dezimal::epsilon();

    Dezimal term(1);
    Dezimal sum(1);

    for (unsigned int n = 1; n < 96; ++n) {
        const unsigned int denominator =
            (2u * n - 1u) * (2u * n);

        term = term * squared / Dezimal(denominator);

        if (n % 2u == 1u)
            sum -= term;
        else
            sum += term;

        if (abs(term) < limit)
            break;
    }

    return sum;
}

// Rasterisation only needs floating-point accuracy. The string-based series
// above is far too slow for per-point/per-frame work, so hot loops use the
// platform's native trigonometry while the public geometry stays decimal.
inline double sinFast(const Dezimal& radians) {
    return std::sin(radians.toDouble());
}

inline double cosFast(const Dezimal& radians) {
    return std::cos(radians.toDouble());
}

inline Dezimal min(const Dezimal& a, const Dezimal& b) {
    return a < b ? a : b;
}

inline Dezimal max(const Dezimal& a, const Dezimal& b) {
    return a < b ? b : a;
}

template <typename T, typename U, typename V>
Dezimal clamp(const T& value, const U& low, const V& high) {
    const Dezimal result(value);
    const Dezimal lower(low);
    const Dezimal upper(high);

    if (result < lower)
        return lower;

    if (result > upper)
        return upper;

    return result;
}
