// Pure euser.dll-backed C runtime subset for Symbian S60v3 FP2 (zero estlib.dll dependency!).
#include <e32std.h>
#include <e32math.h>
#include <stdarg.h>
#include <stddef.h>

extern "C" {

void* malloc(size_t sz) {
    return User::Alloc(sz > 0 ? (TInt)sz : 1);
}

void* calloc(size_t n, size_t sz) {
    size_t total = n * sz;
    return User::AllocZ(total > 0 ? (TInt)total : 1);
}

void* realloc(void* p, size_t sz) {
    if (!p) return malloc(sz);
    if (sz == 0) { User::Free(p); return NULL; }
    return User::ReAlloc(p, (TInt)sz);
}

void free(void* p) {
    if (p) User::Free(p);
}

void* memcpy(void* dst, const void* src, size_t n) {
    unsigned char* d = (unsigned char*)dst;
    const unsigned char* s = (const unsigned char*)src;
    for (size_t i = 0; i < n; ++i) d[i] = s[i];
    return dst;
}

void* memmove(void* dst, const void* src, size_t n) {
    unsigned char* d = (unsigned char*)dst;
    const unsigned char* s = (const unsigned char*)src;
    if (d < s) {
        for (size_t i = 0; i < n; ++i) d[i] = s[i];
    } else if (d > s) {
        for (size_t i = n; i > 0; --i) d[i - 1] = s[i - 1];
    }
    return dst;
}

void* memset(void* dst, int c, size_t n) {
    unsigned char* d = (unsigned char*)dst;
    unsigned char v = (unsigned char)c;
    for (size_t i = 0; i < n; ++i) d[i] = v;
    return dst;
}

void* memchr(const void* s, int c, size_t n) {
    const unsigned char* p = (const unsigned char*)s;
    unsigned char ch = (unsigned char)c;
    for (size_t i = 0; i < n; ++i) {
        if (p[i] == ch) return (void*)(p + i);
    }
    return NULL;
}

size_t strlen(const char* s) {
    if (!s) return 0;
    size_t n = 0;
    while (s[n]) ++n;
    return n;
}

char* strcpy(char* dst, const char* src) {
    char* d = dst;
    while ((*d++ = *src++) != 0) {}
    return dst;
}

char* strncpy(char* dst, const char* src, size_t n) {
    size_t i = 0;
    for (; i < n && src[i]; ++i) dst[i] = src[i];
    for (; i < n; ++i) dst[i] = 0;
    return dst;
}

int strcmp(const char* a, const char* b) {
    while (*a && (*a == *b)) { ++a; ++b; }
    return (int)(unsigned char)*a - (int)(unsigned char)*b;
}

int strncmp(const char* a, const char* b, size_t n) {
    for (size_t i = 0; i < n; ++i) {
        unsigned char ca = (unsigned char)a[i];
        unsigned char cb = (unsigned char)b[i];
        if (ca != cb || ca == 0) return (int)ca - (int)cb;
    }
    return 0;
}

char* strchr(const char* s, int c) {
    char ch = (char)c;
    while (*s) {
        if (*s == ch) return (char*)s;
        ++s;
    }
    return ch == 0 ? (char*)s : NULL;
}

int abs(int x) { return x < 0 ? -x : x; }

int atoi(const char* s) {
    if (!s) return 0;
    while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') ++s;
    int neg = 0;
    if (*s == '-') { neg = 1; ++s; }
    else if (*s == '+') { ++s; }
    int v = 0;
    while (*s >= '0' && *s <= '9') {
        v = v * 10 + (*s - '0');
        ++s;
    }
    return neg ? -v : v;
}

unsigned long strtoul(const char* s, char** endptr, int base) {
    if (!s) { if (endptr) *endptr = NULL; return 0; }
    while (*s == ' ' || *s == '\t') ++s;
    if (base == 0) base = 10;
    unsigned long v = 0;
    while (*s) {
        int d = -1;
        if (*s >= '0' && *s <= '9') d = *s - '0';
        else if (*s >= 'a' && *s <= 'f') d = *s - 'a' + 10;
        else if (*s >= 'A' && *s <= 'F') d = *s - 'A' + 10;
        if (d < 0 || d >= base) break;
        v = v * (unsigned long)base + (unsigned long)d;
        ++s;
    }
    if (endptr) *endptr = (char*)s;
    return v;
}

double strtod(const char* s, char** endptr) {
    if (!s) { if (endptr) *endptr = NULL; return 0.0; }
    const char* p = s;
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') ++p;
    int neg = 0;
    if (*p == '-') { neg = 1; ++p; }
    else if (*p == '+') { ++p; }
    const char* startDigits = p;
    double val = 0.0;
    while (*p >= '0' && *p <= '9') {
        val = val * 10.0 + (double)(*p - '0');
        ++p;
    }
    if (*p == '.') {
        ++p;
        double scale = 0.1;
        while (*p >= '0' && *p <= '9') {
            val += (double)(*p - '0') * scale;
            scale *= 0.1;
            ++p;
        }
    }
    if (p == startDigits) {
        if (endptr) *endptr = (char*)s;
        return 0.0;
    }
    if (*p == 'e' || *p == 'E') {
        const char* ep = p + 1;
        int eneg = 0;
        if (*ep == '-') { eneg = 1; ++ep; }
        else if (*ep == '+') { ++ep; }
        if (*ep >= '0' && *ep <= '9') {
            int expv = 0;
            while (*ep >= '0' && *ep <= '9') { expv = expv * 10 + (*ep - '0'); ++ep; }
            p = ep;
            double mult = 1.0;
            for (int i = 0; i < expv && i < 30; ++i) mult *= 10.0;
            if (eneg) val /= mult; else val *= mult;
        }
    }
    if (endptr) *endptr = (char*)p;
    return neg ? -val : val;
}

double atof(const char* s) { return strtod(s, NULL); }

// Math functions backed directly by Symbian euser Math class
double sqrt(double x) {
    if (x <= 0.0) return 0.0;
    TReal res = 0.0;
    Math::Sqrt(res, x);
    return (double)res;
}

double sin(double x) {
    TReal res = 0.0;
    Math::Sin(res, x);
    return (double)res;
}

double cos(double x) {
    TReal res = 0.0;
    Math::Cos(res, x);
    return (double)res;
}

double fabs(double x) { return x < 0.0 ? -x : x; }

double floor(double x) {
    TReal res = 0.0;
    Math::Int(res, x);
    if (x < 0.0 && (double)res > x) res -= 1.0;
    return (double)res;
}

double ceil(double x) {
    TReal res = 0.0;
    Math::Int(res, x);
    if (x > 0.0 && (double)res < x) res += 1.0;
    return (double)res;
}

// Lightweight sprintf supporting %d, %0Nd, %u, %s, %c, %.Nf, %%
static char* AppendUnsigned(char* out, unsigned long v, int minWidth, char pad) {
    char tmp[24];
    int n = 0;
    if (v == 0) tmp[n++] = '0';
    else while (v > 0 && n < 22) { tmp[n++] = (char)('0' + (v % 10)); v /= 10; }
    while (n < minWidth) tmp[n++] = pad;
    for (int i = n - 1; i >= 0; --i) *out++ = tmp[i];
    return out;
}

int sprintf(char* buf, const char* fmt, ...) {
    __builtin_va_list ap;
    __builtin_va_start(ap, fmt);
    char* out = buf;
    for (const char* p = fmt; *p; ++p) {
        if (*p != '%') { *out++ = *p; continue; }
        ++p;
        if (*p == '%') { *out++ = '%'; continue; }
        char pad = ' ';
        int width = 0;
        int prec = -1;
        if (*p == '0') { pad = '0'; ++p; }
        while (*p >= '0' && *p <= '9') { width = width * 10 + (*p - '0'); ++p; }
        if (*p == '.') {
            ++p;
            prec = 0;
            while (*p >= '0' && *p <= '9') { prec = prec * 10 + (*p - '0'); ++p; }
        }
        if (*p == 'l') ++p;
        if (*p == 'd' || *p == 'i') {
            int v = __builtin_va_arg(ap, int);
            unsigned long uv;
            if (v < 0) {
                *out++ = '-';
                uv = (unsigned long)(-(long)v);
                if (width > 0) --width;
            } else {
                uv = (unsigned long)v;
            }
            out = AppendUnsigned(out, uv, width, pad);
        } else if (*p == 'u') {
            unsigned int v = __builtin_va_arg(ap, unsigned int);
            out = AppendUnsigned(out, (unsigned long)v, width, pad);
        } else if (*p == 's') {
            const char* s = __builtin_va_arg(ap, const char*);
            if (!s) s = "";
            while (*s) *out++ = *s++;
        } else if (*p == 'c') {
            *out++ = (char)__builtin_va_arg(ap, int);
        } else if (*p == 'f') {
            double v = __builtin_va_arg(ap, double);
            if (prec < 0) prec = 1;
            if (prec > 6) prec = 6;
            if (v < 0.0) { *out++ = '-'; v = -v; }
            double mult = 1.0;
            for (int i = 0; i < prec; ++i) mult *= 10.0;
            unsigned long scaled = (unsigned long)(v * mult + 0.5);
            unsigned long ip = scaled / (unsigned long)mult;
            unsigned long fp = scaled % (unsigned long)mult;
            out = AppendUnsigned(out, ip, 1, '0');
            if (prec > 0) {
                *out++ = '.';
                out = AppendUnsigned(out, fp, prec, '0');
            }
        }
    }
    *out = 0;
    __builtin_va_end(ap);
    return (int)(out - buf);
}

} // extern "C"
