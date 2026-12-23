/* Unity's math types with Unity's conventions (left handed, y up, quaternion x,y,z,w). */
#ifndef UMATH_H
#define UMATH_H
#include "core.h"
#include <math.h>

#define PI_F 3.14159265f
#define DEG2RAD 0.0174532925f
#define RAD2DEG 57.2957795f
#define INFINITY_F 1e30f

struct Vector2 {
    float x, y;
    Vector2() : x(0), y(0) {}
    Vector2(float a, float b) : x(a), y(b) {}
    Vector2 operator+(const Vector2 &o) const { return Vector2(x + o.x, y + o.y); }
    Vector2 operator-(const Vector2 &o) const { return Vector2(x - o.x, y - o.y); }
    Vector2 operator*(float s) const { return Vector2(x * s, y * s); }
    float sqrMagnitude() const { return x * x + y * y; }
    float magnitude() const { return sqrtf(x * x + y * y); }
};

struct Vector3 {
    float x, y, z;
    Vector3() : x(0), y(0), z(0) {}
    Vector3(float a, float b, float c) : x(a), y(b), z(c) {}
    Vector3 operator+(const Vector3 &o) const { return Vector3(x + o.x, y + o.y, z + o.z); }
    Vector3 operator-(const Vector3 &o) const { return Vector3(x - o.x, y - o.y, z - o.z); }
    Vector3 operator-() const { return Vector3(-x, -y, -z); }
    Vector3 operator*(float s) const { return Vector3(x * s, y * s, z * s); }
    Vector3 operator/(float s) const { float i = 1.0f / s; return Vector3(x * i, y * i, z * i); }
    Vector3 &operator+=(const Vector3 &o) { x += o.x; y += o.y; z += o.z; return *this; }
    Vector3 &operator-=(const Vector3 &o) { x -= o.x; y -= o.y; z -= o.z; return *this; }
    Vector3 &operator*=(float s) { x *= s; y *= s; z *= s; return *this; }
    bool operator==(const Vector3 &o) const { return (*this - o).sqrMagnitude() < 1e-10f; }
    bool operator!=(const Vector3 &o) const { return !(*this == o); }
    float sqrMagnitude() const { return x * x + y * y + z * z; }
    float magnitude() const { return sqrtf(x * x + y * y + z * z); }
    Vector3 normalized() const { float m = magnitude(); return m > 1e-5f ? *this / m : Vector3(); }
    void Normalize() { *this = normalized(); }
    float operator[](int i) const { return i == 0 ? x : i == 1 ? y : z; }
    static Vector3 zero() { return Vector3(); }
    static Vector3 one() { return Vector3(1, 1, 1); }
    static Vector3 up() { return Vector3(0, 1, 0); }
    static Vector3 forward() { return Vector3(0, 0, 1); }
    static Vector3 right() { return Vector3(1, 0, 0); }
    static float Dot(const Vector3 &a, const Vector3 &b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
    static Vector3 Cross(const Vector3 &a, const Vector3 &b) { return Vector3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
    static float Distance(const Vector3 &a, const Vector3 &b) { return (a - b).magnitude(); }
    static Vector3 Lerp(const Vector3 &a, const Vector3 &b, float t) { if (t < 0) t = 0; if (t > 1) t = 1; return a + (b - a) * t; }
    static Vector3 Scale(const Vector3 &a, const Vector3 &b) { return Vector3(a.x * b.x, a.y * b.y, a.z * b.z); }
    static float Angle(const Vector3 &a, const Vector3 &b);
    static Vector3 Slerp(const Vector3 &a, const Vector3 &b, float t);
    static Vector3 Normalize(const Vector3 &a) { return a.normalized(); }
    static float Magnitude(const Vector3 &a) { return a.magnitude(); }
    static Vector3 RotateTowards(const Vector3 &cur, const Vector3 &target, float maxRad, float maxMag);
};
inline Vector3 operator*(float s, const Vector3 &v) { return v * s; }

struct Color {
    float r, g, b, a;
    Color() : r(0), g(0), b(0), a(0) {}
    Color(float R, float G, float B, float A = 1) : r(R), g(G), b(B), a(A) {}
    static Color white() { return Color(1, 1, 1, 1); }
    static Color red() { return Color(1, 0, 0, 1); }
    static Color black() { return Color(0, 0, 0, 1); }
    static Color Lerp(const Color &x, const Color &y, float t) { if (t < 0) t = 0; if (t > 1) t = 1; return Color(x.r + (y.r - x.r) * t, x.g + (y.g - x.g) * t, x.b + (y.b - x.b) * t, x.a + (y.a - x.a) * t); }
};

struct Rect { float x, y, width, height; Rect() : x(0), y(0), width(0), height(0) {} Rect(float a, float b, float c, float d) : x(a), y(b), width(c), height(d) {} };

struct Quaternion {
    float x, y, z, w;
    Quaternion() : x(0), y(0), z(0), w(1) {}
    Quaternion(float a, float b, float c, float d) : x(a), y(b), z(c), w(d) {}
    static Quaternion identity() { return Quaternion(); }
    Quaternion operator*(const Quaternion &q) const {
        return Quaternion(w * q.x + x * q.w + y * q.z - z * q.y, w * q.y + y * q.w + z * q.x - x * q.z,
                          w * q.z + z * q.w + x * q.y - y * q.x, w * q.w - x * q.x - y * q.y - z * q.z);
    }
    Vector3 operator*(const Vector3 &v) const {
        float x2 = x * 2, y2 = y * 2, z2 = z * 2, xx = x * x2, yy = y * y2, zz = z * z2, xy = x * y2, xz = x * z2, yz = y * z2, wx = w * x2, wy = w * y2, wz = w * z2;
        return Vector3((1 - (yy + zz)) * v.x + (xy - wz) * v.y + (xz + wy) * v.z,
                       (xy + wz) * v.x + (1 - (xx + zz)) * v.y + (yz - wx) * v.z,
                       (xz - wy) * v.x + (yz + wx) * v.y + (1 - (xx + yy)) * v.z);
    }
    Quaternion inverse() const { return Quaternion(-x, -y, -z, w); }
    void normalize() { float l = sqrtf(x * x + y * y + z * z + w * w); if (l > 1e-8f) { l = 1 / l; x *= l; y *= l; z *= l; w *= l; } else { x = y = z = 0; w = 1; } }
    static float Dot(const Quaternion &a, const Quaternion &b) { return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w; }
    static Quaternion Euler(float ex, float ey, float ez);
    static Quaternion Euler(const Vector3 &e) { return Euler(e.x, e.y, e.z); }
    Vector3 eulerAngles() const;
    static Quaternion AngleAxis(float deg, const Vector3 &axis);
    static Quaternion LookRotation(const Vector3 &fwd, const Vector3 &up = Vector3(0, 1, 0));
    static Quaternion Slerp(const Quaternion &a, const Quaternion &b, float t);
    static Quaternion Lerp(const Quaternion &a, const Quaternion &b, float t);
    static Quaternion Inverse(const Quaternion &q) { return q.inverse(); }
    static float Angle(const Quaternion &a, const Quaternion &b);
};

/* column vectors, m[row][col] like Unity's Matrix4x4 */
struct Matrix4x4 {
    float m[4][4];
    static Matrix4x4 identity() { Matrix4x4 r; memset(&r, 0, sizeof r); r.m[0][0] = r.m[1][1] = r.m[2][2] = r.m[3][3] = 1; return r; }
    static Matrix4x4 TRS(const Vector3 &t, const Quaternion &q, const Vector3 &s);
    Matrix4x4 operator*(const Matrix4x4 &o) const;
    bool affine() const;                 /* last row 0 0 0 1 (compared as bits: no float operations) */
    Vector3 MultiplyPoint3x4(const Vector3 &v) const { return Vector3(m[0][0] * v.x + m[0][1] * v.y + m[0][2] * v.z + m[0][3], m[1][0] * v.x + m[1][1] * v.y + m[1][2] * v.z + m[1][3], m[2][0] * v.x + m[2][1] * v.y + m[2][2] * v.z + m[2][3]); }
    Vector3 MultiplyVector(const Vector3 &v) const { return Vector3(m[0][0] * v.x + m[0][1] * v.y + m[0][2] * v.z, m[1][0] * v.x + m[1][1] * v.y + m[1][2] * v.z, m[2][0] * v.x + m[2][1] * v.y + m[2][2] * v.z); }
    Matrix4x4 inverseAffine() const;
};

struct Mathf {
    static float Abs(float v) { return v < 0 ? -v : v; }
    static int Abs(int v) { return v < 0 ? -v : v; }
    static float Min(float a, float b) { return a < b ? a : b; }
    static float Max(float a, float b) { return a > b ? a : b; }
    static int Min(int a, int b) { return a < b ? a : b; }
    static int Max(int a, int b) { return a > b ? a : b; }
    static float Clamp(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
    static int Clamp(int v, int a, int b) { return v < a ? a : v > b ? b : v; }
    static float Clamp01(float v) { return Clamp(v, 0.0f, 1.0f); }
    static float Lerp(float a, float b, float t) { return a + (b - a) * Clamp01(t); }
    static float Sin(float v) { return sinf(v); }
    static float Cos(float v) { return cosf(v); }
    static float Sqrt(float v) { return sqrtf(v); }
    static float Pow(float a, float b) { return powf(a, b); }
    static float Sign(float v) { return v >= 0 ? 1.0f : -1.0f; }
    static float Atan2(float y, float x) { return atan2f(y, x); }
    static float Repeat(float t, float l) { return t - floorf(t / l) * l; }
    static float LerpAngle(float a, float b, float t) { float d = Repeat(b - a, 360); if (d > 180) d -= 360; return a + d * Clamp01(t); }
    static float DeltaAngle(float a, float b) { float d = Repeat(b - a, 360); if (d > 180) d -= 360; return d; }
    static float MoveTowards(float c, float t, float d) { if (Abs(t - c) <= d) return t; return c + Sign(t - c) * d; }
    static float SmoothStep(float a, float b, float t) { t = Clamp01(t); t = -2 * t * t * t + 3 * t * t; return b * t + a * (1 - t); }
    static int RoundToInt(float v) { return (int)floorf(v + 0.5f); }
    static int FloorToInt(float v) { return (int)floorf(v); }
};

struct Random {
    static u32 seed;
    static u32 next() { seed = seed * 1664525u + 1013904223u; return seed >> 8; }
    static float value() { return (next() & 0xffffff) / 16777215.0f; }
    static float Range(float a, float b) { return a + (b - a) * value(); }
    static int Range(int a, int b) { if (b <= a) return a; return a + (int)(next() % (u32)(b - a)); }   /* b excluded */
    static float RandomRange(float a, float b) { return Range(a, b); }
    static int RandomRange(int a, int b) { return Range(a, b); }
};

struct Ray { Vector3 origin, direction; Ray() {} Ray(const Vector3 &o, const Vector3 &d) : origin(o), direction(d.normalized()) {} Vector3 GetPoint(float t) const { return origin + direction * t; } };
#endif
