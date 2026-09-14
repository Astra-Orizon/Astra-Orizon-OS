#include <locale.h>
#include <math.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void *memcpy(void *destination, const void *source, size_t size)
{
    unsigned char *out = (unsigned char *)destination;
    const unsigned char *in = (const unsigned char *)source;

    while (size-- != 0u)
        *out++ = *in++;
    return destination;
}

void *memmove(void *destination, const void *source, size_t size)
{
    unsigned char *out = (unsigned char *)destination;
    const unsigned char *in = (const unsigned char *)source;

    if (out < in) {
        while (size-- != 0u)
            *out++ = *in++;
    }
    else if (out > in) {
        out += size;
        in += size;
        while (size-- != 0u)
            *--out = *--in;
    }
    return destination;
}

void *memset(void *destination, int value, size_t size)
{
    unsigned char *out = (unsigned char *)destination;

    while (size-- != 0u)
        *out++ = (unsigned char)value;
    return destination;
}

int memcmp(const void *left, const void *right, size_t size)
{
    const unsigned char *a = (const unsigned char *)left;
    const unsigned char *b = (const unsigned char *)right;

    while (size-- != 0u) {
        if (*a != *b)
            return *a < *b ? -1 : 1;
        a++;
        b++;
    }
    return 0;
}

size_t strlen(const char *text)
{
    size_t length = 0u;

    while (text[length] != '\0')
        length++;
    return length;
}

char *strcpy(char *destination, const char *source)
{
    char *result = destination;

    do {
        *destination++ = *source;
    } while (*source++ != '\0');
    return result;
}

int strcmp(const char *left, const char *right)
{
    while (*left != '\0' && *left == *right) {
        left++;
        right++;
    }
    return (unsigned char)*left - (unsigned char)*right;
}

int strcoll(const char *left, const char *right)
{
    return strcmp(left, right);
}

char *strchr(const char *text, int character)
{
    char wanted = (char)character;

    for (;;) {
        if (*text == wanted)
            return (char *)text;
        if (*text == '\0')
            return (char *)0;
        text++;
    }
}

char *strpbrk(const char *text, const char *accept)
{
    while (*text != '\0') {
        const char *candidate = accept;
        while (*candidate != '\0') {
            if (*text == *candidate)
                return (char *)text;
            candidate++;
        }
        text++;
    }
    return (char *)0;
}

size_t strspn(const char *text, const char *accept)
{
    size_t length = 0u;

    while (text[length] != '\0') {
        const char *candidate = accept;
        int found = 0;
        while (*candidate != '\0') {
            if (text[length] == *candidate) {
                found = 1;
                break;
            }
            candidate++;
        }
        if (!found)
            break;
        length++;
    }
    return length;
}

static char decimal_point[] = ".";
static struct lconv astra_locale = { decimal_point };

struct lconv *localeconv(void)
{
    return &astra_locale;
}

int abs(int value)
{
    return value < 0 ? -value : value;
}

typedef union {
    float value;
    uint32_t bits;
} FloatBits;

static float quiet_nan(void)
{
    FloatBits value;
    value.bits = 0x7fc00000u;
    return value.value;
}

static int float_is_special(float value)
{
    FloatBits bits;
    bits.value = value;
    return (bits.bits & 0x7f800000u) == 0x7f800000u;
}

float fabsf(float value)
{
    FloatBits bits;
    bits.value = value;
    bits.bits &= 0x7fffffffu;
    return bits.value;
}

float floorf(float value)
{
    int integer;

    if (float_is_special(value) || value >= 2147483648.0f || value <= -2147483648.0f)
        return value;
    integer = (int)value;
    if ((float)integer > value)
        integer--;
    return (float)integer;
}

float ceilf(float value)
{
    int integer;

    if (float_is_special(value) || value >= 2147483648.0f || value <= -2147483648.0f)
        return value;
    integer = (int)value;
    if ((float)integer < value)
        integer++;
    return (float)integer;
}

float ldexpf(float value, int exponent)
{
    if (float_is_special(value) || value == 0.0f)
        return value;
    while (exponent > 0) {
        value *= 2.0f;
        exponent--;
    }
    while (exponent < 0) {
        value *= 0.5f;
        exponent++;
    }
    return value;
}

float frexpf(float value, int *exponent)
{
    float magnitude;
    int result_exponent = 0;

    if (value == 0.0f || float_is_special(value)) {
        *exponent = 0;
        return value;
    }

    magnitude = fabsf(value);
    while (magnitude >= 1.0f) {
        magnitude *= 0.5f;
        result_exponent++;
    }
    while (magnitude < 0.5f) {
        magnitude *= 2.0f;
        result_exponent--;
    }
    *exponent = result_exponent;
    return value < 0.0f ? -magnitude : magnitude;
}

float fmodf(float dividend, float divisor)
{
    float quotient;

    if (divisor == 0.0f || float_is_special(dividend))
        return quiet_nan();
    if (float_is_special(divisor))
        return dividend;

    quotient = dividend / divisor;
    if (quotient >= 2147483648.0f || quotient <= -2147483648.0f)
        return 0.0f;
    return dividend - (float)((int)quotient) * divisor;
}

static float natural_log(float value)
{
    const float ln2 = 0.69314718056f;
    float reduced = value;
    float ratio;
    float ratio_squared;
    float term;
    float sum;
    int exponent = 0;

    while (reduced >= 2.0f) {
        reduced *= 0.5f;
        exponent++;
    }
    while (reduced < 1.0f) {
        reduced *= 2.0f;
        exponent--;
    }

    ratio = (reduced - 1.0f) / (reduced + 1.0f);
    ratio_squared = ratio * ratio;
    term = ratio;
    sum = term;
    for (int divisor = 3; divisor <= 23; divisor += 2) {
        term *= ratio_squared;
        sum += term / (float)divisor;
    }
    return 2.0f * sum + (float)exponent * ln2;
}

static float natural_exp(float value)
{
    const float ln2 = 0.69314718056f;
    int power = (int)(value / ln2);
    float remainder = value - (float)power * ln2;
    float term = 1.0f;
    float sum = 1.0f;

    for (int index = 1; index <= 14; index++) {
        term *= remainder / (float)index;
        sum += term;
    }
    return ldexpf(sum, power);
}

float powf(float base, float exponent)
{
    int integer_exponent;
    int negative_exponent;
    float result;
    float factor;

    if (exponent == 0.0f)
        return 1.0f;
    if (base == 0.0f)
        return exponent > 0.0f ? 0.0f : HUGE_VALF;

    if (exponent > -2147483648.0f && exponent < 2147483648.0f &&
        (float)(int)exponent == exponent) {
        integer_exponent = (int)exponent;
        negative_exponent = integer_exponent < 0;
        if (negative_exponent)
            integer_exponent = -integer_exponent;
        result = 1.0f;
        factor = base;
        while (integer_exponent != 0) {
            if (integer_exponent & 1)
                result *= factor;
            factor *= factor;
            integer_exponent >>= 1;
        }
        return negative_exponent ? 1.0f / result : result;
    }

    if (base < 0.0f)
        return quiet_nan();
    return natural_exp(exponent * natural_log(base));
}

static int ascii_space(char character)
{
    return character == ' ' || character == '\t' || character == '\n' ||
           character == '\r' || character == '\f' || character == '\v';
}

static int ascii_lower(int character)
{
    if (character >= 'A' && character <= 'Z')
        return character + ('a' - 'A');
    return character;
}

static int digit_value(char character)
{
    if (character >= '0' && character <= '9')
        return character - '0';
    character = (char)ascii_lower(character);
    if (character >= 'a' && character <= 'f')
        return character - 'a' + 10;
    return -1;
}

float strtof(const char *text, char **end_pointer)
{
    const char *start = text;
    const char *cursor;
    float result = 0.0f;
    int sign = 1;
    int digits = 0;
    int fractional_digits = 0;
    int exponent = 0;
    int exponent_sign = 1;
    int hexadecimal = 0;

    while (ascii_space(*text))
        text++;
    if (*text == '+' || *text == '-') {
        if (*text == '-')
            sign = -1;
        text++;
    }

    cursor = text;
    if (ascii_lower(cursor[0]) == 'i' && ascii_lower(cursor[1]) == 'n' &&
        ascii_lower(cursor[2]) == 'f') {
        cursor += 3;
        result = HUGE_VALF;
        if (end_pointer != (char **)0)
            *end_pointer = (char *)cursor;
        return sign < 0 ? -result : result;
    }
    if (ascii_lower(cursor[0]) == 'n' && ascii_lower(cursor[1]) == 'a' &&
        ascii_lower(cursor[2]) == 'n') {
        cursor += 3;
        if (end_pointer != (char **)0)
            *end_pointer = (char *)cursor;
        return quiet_nan();
    }

    if (cursor[0] == '0' && ascii_lower(cursor[1]) == 'x') {
        hexadecimal = 1;
        cursor += 2;
    }

    while (digit_value(*cursor) >= 0 &&
           digit_value(*cursor) < (hexadecimal ? 16 : 10)) {
        result = result * (hexadecimal ? 16.0f : 10.0f) + (float)digit_value(*cursor);
        cursor++;
        digits++;
    }

    if (*cursor == '.') {
        cursor++;
        while (digit_value(*cursor) >= 0 &&
               digit_value(*cursor) < (hexadecimal ? 16 : 10)) {
            result = result * (hexadecimal ? 16.0f : 10.0f) + (float)digit_value(*cursor);
            cursor++;
            digits++;
            fractional_digits++;
        }
    }

    if (digits == 0) {
        if (end_pointer != (char **)0)
            *end_pointer = (char *)start;
        return 0.0f;
    }

    if ((!hexadecimal && ascii_lower(*cursor) == 'e') ||
        (hexadecimal && ascii_lower(*cursor) == 'p')) {
        const char *exponent_start = cursor++;
        int exponent_digits = 0;
        if (*cursor == '+' || *cursor == '-') {
            if (*cursor == '-')
                exponent_sign = -1;
            cursor++;
        }
        while (*cursor >= '0' && *cursor <= '9') {
            if (exponent < 10000)
                exponent = exponent * 10 + (*cursor - '0');
            cursor++;
            exponent_digits++;
        }
        if (exponent_digits == 0) {
            cursor = exponent_start;
            exponent = 0;
            exponent_sign = 1;
        }
    }

    if (hexadecimal) {
        result = ldexpf(result, exponent_sign * exponent - 4 * fractional_digits);
    }
    else {
        exponent = exponent_sign * exponent - fractional_digits;
        while (exponent > 0) {
            result *= 10.0f;
            exponent--;
        }
        while (exponent < 0) {
            result *= 0.1f;
            exponent++;
        }
    }

    if (end_pointer != (char **)0)
        *end_pointer = (char *)cursor;
    return sign < 0 ? -result : result;
}

typedef struct {
    char *buffer;
    size_t size;
    size_t count;
} FormatOutput;

static void format_character(FormatOutput *output, char character)
{
    if (output->size != 0u && output->count + 1u < output->size)
        output->buffer[output->count] = character;
    output->count++;
}

static void format_text(FormatOutput *output, const char *text)
{
    while (*text != '\0')
        format_character(output, *text++);
}

static void format_unsigned(FormatOutput *output, unsigned int value, unsigned int base)
{
    static const char digits[] = "0123456789abcdef";
    char buffer[16];
    unsigned int position = sizeof(buffer);

    do {
        buffer[--position] = digits[value % base];
        value /= base;
    } while (value != 0u);
    while (position < sizeof(buffer))
        format_character(output, buffer[position++]);
}

static void format_float(FormatOutput *output, float value, int precision)
{
    FloatBits bits;
    float magnitude;
    float normalized;
    int exponent = 0;
    int digits[10];
    int use_scientific;
    int last;

    bits.value = value;
    if ((bits.bits & 0x7fffffffu) > 0x7f800000u) {
        format_text(output, "nan");
        return;
    }
    if ((bits.bits & 0x7fffffffu) == 0x7f800000u) {
        if (bits.bits & 0x80000000u)
            format_character(output, '-');
        format_text(output, "inf");
        return;
    }
    if (bits.bits & 0x80000000u) {
        format_character(output, '-');
        value = -value;
    }
    if (value == 0.0f) {
        format_character(output, '0');
        return;
    }

    if (precision < 1)
        precision = 1;
    if (precision > 9)
        precision = 9;

    magnitude = value;
    while (magnitude >= 10.0f) {
        magnitude *= 0.1f;
        exponent++;
    }
    while (magnitude < 1.0f) {
        magnitude *= 10.0f;
        exponent--;
    }
    normalized = magnitude;
    for (int index = 0; index <= precision; index++) {
        int digit = (int)normalized;
        digits[index] = digit;
        normalized = (normalized - (float)digit) * 10.0f;
    }
    if (digits[precision] >= 5) {
        int index = precision - 1;
        while (index >= 0 && digits[index] == 9) {
            digits[index] = 0;
            index--;
        }
        if (index < 0) {
            digits[0] = 1;
            for (index = 1; index < precision; index++)
                digits[index] = 0;
            exponent++;
        }
        else {
            digits[index]++;
        }
    }

    last = precision - 1;
    while (last > 0 && digits[last] == 0)
        last--;
    use_scientific = exponent < -4 || exponent >= precision;

    if (use_scientific) {
        format_character(output, (char)('0' + digits[0]));
        if (last > 0) {
            format_character(output, '.');
            for (int index = 1; index <= last; index++)
                format_character(output, (char)('0' + digits[index]));
        }
        format_character(output, 'e');
        if (exponent < 0) {
            format_character(output, '-');
            exponent = -exponent;
        }
        else {
            format_character(output, '+');
        }
        if (exponent < 10)
            format_character(output, '0');
        format_unsigned(output, (unsigned int)exponent, 10u);
    }
    else {
        int decimal_position = exponent + 1;
        if (decimal_position <= 0) {
            format_text(output, "0.");
            for (int index = 0; index < -decimal_position; index++)
                format_character(output, '0');
            for (int index = 0; index <= last; index++)
                format_character(output, (char)('0' + digits[index]));
        }
        else {
            int index = 0;
            while (index < decimal_position) {
                format_character(output,
                    (char)('0' + (index < precision ? digits[index] : 0)));
                index++;
            }
            if (last >= decimal_position) {
                format_character(output, '.');
                while (index <= last)
                    format_character(output, (char)('0' + digits[index++]));
            }
        }
    }
}

static int format_v(char *buffer, size_t size, const char *format, va_list arguments)
{
    FormatOutput output = { buffer, size, 0u };

    while (*format != '\0') {
        int precision = 7;

        if (*format != '%') {
            format_character(&output, *format++);
            continue;
        }
        format++;
        if (*format == '%') {
            format_character(&output, *format++);
            continue;
        }

        while (*format == '-' || *format == '+' || *format == ' ' || *format == '0' || *format == '#')
            format++;
        while (*format >= '0' && *format <= '9')
            format++;
        if (*format == '.') {
            precision = 0;
            format++;
            while (*format >= '0' && *format <= '9') {
                precision = precision * 10 + (*format - '0');
                format++;
            }
        }
        while (*format == 'l' || *format == 'h' || *format == 'L' || *format == 'z')
            format++;

        switch (*format) {
        case 'd': {
            int value = va_arg(arguments, int);
            if (value < 0) {
                format_character(&output, '-');
                format_unsigned(&output, 0u - (unsigned int)value, 10u);
            }
            else {
                format_unsigned(&output, (unsigned int)value, 10u);
            }
            break;
        }
        case 'u':
            format_unsigned(&output, va_arg(arguments, unsigned int), 10u);
            break;
        case 'x':
            format_unsigned(&output, va_arg(arguments, unsigned int), 16u);
            break;
        case 'c':
            format_character(&output, (char)va_arg(arguments, int));
            break;
        case 's': {
            const char *text = va_arg(arguments, const char *);
            format_text(&output, text != (const char *)0 ? text : "(null)");
            break;
        }
        case 'f':
        case 'g':
            format_float(&output, (float)va_arg(arguments, double), precision);
            break;
        default:
            format_character(&output, '%');
            if (*format != '\0')
                format_character(&output, *format);
            break;
        }
        if (*format != '\0')
            format++;
    }

    if (size != 0u) {
        size_t terminator = output.count < size ? output.count : size - 1u;
        buffer[terminator] = '\0';
    }
    return (int)output.count;
}

int vsnprintf(char *buffer, size_t size, const char *format, va_list arguments)
{
    return format_v(buffer, size, format, arguments);
}

int snprintf(char *buffer, size_t size, const char *format, ...)
{
    va_list arguments;
    int result;

    va_start(arguments, format);
    result = format_v(buffer, size, format, arguments);
    va_end(arguments);
    return result;
}

int sprintf(char *buffer, const char *format, ...)
{
    va_list arguments;
    int result;

    va_start(arguments, format);
    result = format_v(buffer, (size_t)-1, format, arguments);
    va_end(arguments);
    return result;
}

void abort(void)
{
#if defined(__i386__)
    __asm__ volatile("cli");
    for (;;)
        __asm__ volatile("hlt");
#else
    for (;;) {
    }
#endif
}
