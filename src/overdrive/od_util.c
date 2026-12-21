#include "od.h"

int od_strlen(const char* s) {
    int n = 0;
    while (s[n] != '\0') {
        n++;
    }
    return n;
}

void od_cat(char* dst, int size, const char* src) {
    int n = od_strlen(dst);
    int i = 0;
    while (n < size - 1 && src[i] != '\0') {
        dst[n++] = src[i++];
    }
    dst[n] = '\0';
}

int od_fmt_int(char* out, int outSize, int value) {
    char tmp[16];
    int digits = 0;
    int n = 0;
    int i;
    unsigned int v;

    if (outSize <= 0) {
        return 0;
    }
    if (value < 0) {
        if (n < outSize - 1) {
            out[n++] = '-';
        }
        v = (unsigned int) (-(value + 1)) + 1u; /* safe for INT_MIN */
    } else {
        v = (unsigned int) value;
    }
    if (v == 0) {
        tmp[digits++] = '0';
    }
    while (v > 0) {
        tmp[digits++] = (char) ('0' + (v % 10u));
        v /= 10u;
    }
    for (i = digits - 1; i >= 0; i--) {
        if (n < outSize - 1) {
            out[n++] = tmp[i];
        }
        if (i > 0 && (i % 3) == 0 && n < outSize - 1) {
            out[n++] = ',';
        }
    }
    out[n] = '\0';
    return n;
}

void od_cat_int(char* dst, int size, int value) {
    char tmp[24];
    od_fmt_int(tmp, (int) sizeof(tmp), value);
    od_cat(dst, size, tmp);
}

void od_cat_fixed2(char* dst, int size, int valueX100) {
    char tmp[24];
    int n = 0;
    int whole;
    int frac;
    int neg = 0;

    if (valueX100 < 0) {
        neg = 1;
        valueX100 = -valueX100;
    }
    whole = valueX100 / 100;
    frac = valueX100 % 100;
    if (neg) {
        tmp[n++] = '-';
    }
    tmp[n] = '\0';
    od_cat(tmp, (int) sizeof(tmp), "");
    od_cat(dst, size, tmp);
    od_cat_int(dst, size, whole);
    tmp[0] = '.';
    tmp[1] = (char) ('0' + frac / 10);
    tmp[2] = (char) ('0' + frac % 10);
    tmp[3] = '\0';
    od_cat(dst, size, tmp);
}
