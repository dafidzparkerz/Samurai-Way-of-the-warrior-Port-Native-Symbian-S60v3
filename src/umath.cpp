#include "umath.h"

u32 Random::seed = 12345;

float Vector3::Angle(const Vector3 &a, const Vector3 &b)
{
    float d = Dot(a.normalized(), b.normalized());
    if (d > 1) d = 1; if (d < -1) d = -1;
    return acosf(d) * RAD2DEG;
}

Vector3 Vector3::Slerp(const Vector3 &a, const Vector3 &b, float t)
{
    t = Mathf::Clamp01(t);
    float la = a.magnitude(), lb = b.magnitude();
    if (la < 1e-6f || lb < 1e-6f) return Lerp(a, b, t);
    Vector3 na = a / la, nb = b / lb;
    float d = Mathf::Clamp(Dot(na, nb), -1.0f, 1.0f);
    float th = acosf(d) * t;
    Vector3 rel = nb - na * d;
    float rl = rel.magnitude();
    Vector3 dir;
    if (rl < 1e-6f) dir = na;
    else dir = na * cosf(th) + (rel / rl) * sinf(th);
    return dir * (la + (lb - la) * t);
}

Vector3 Vector3::RotateTowards(const Vector3 &cur, const Vector3 &target, float maxRad, float maxMag)
{
    float a = Angle(cur, target) * DEG2RAD;
    if (a < 1e-6f) return target;
    return Slerp(cur, target, Mathf::Min(1.0f, maxRad / a));
}

/* Unity applies z, then x, then y */
Quaternion Quaternion::Euler(float ex, float ey, float ez)
{
    Quaternion qx = AngleAxis(ex, Vector3(1, 0, 0)), qy = AngleAxis(ey, Vector3(0, 1, 0)), qz = AngleAxis(ez, Vector3(0, 0, 1));
    return qy * qx * qz;
}

Quaternion Quaternion::AngleAxis(float deg, const Vector3 &axis)
{
    Vector3 n = axis.normalized();
    float h = deg * DEG2RAD * 0.5f, s = sinf(h);
    return Quaternion(n.x * s, n.y * s, n.z * s, cosf(h));
}

static float wrap360(float a) { a = fmodf(a, 360.0f); if (a < 0) a += 360; return a; }

Vector3 Quaternion::eulerAngles() const
{
    /* inverse of Euler(): rotation matrix R = Ry Rx Rz */
    Vector3 f = (*this) * Vector3(0, 0, 1), u = (*this) * Vector3(0, 1, 0), r = (*this) * Vector3(1, 0, 0);
    float sx = -f.y; if (sx > 1) sx = 1; if (sx < -1) sx = -1;
    float ax = asinf(sx), ay, az;
    if (fabsf(sx) < 0.9999f) { ay = atan2f(f.x, f.z); az = atan2f(r.y, u.y); }
    else { ay = atan2f(-r.z, r.x); az = 0; }
    return Vector3(wrap360(ax * RAD2DEG), wrap360(ay * RAD2DEG), wrap360(az * RAD2DEG));
}

Quaternion Quaternion::LookRotation(const Vector3 &fwd, const Vector3 &up)
{
    Vector3 f = fwd.normalized();
    if (f.sqrMagnitude() < 1e-8f) return Quaternion();
    Vector3 r = Vector3::Cross(up, f);
    if (r.sqrMagnitude() < 1e-8f) r = Vector3::Cross(Vector3(0, 0, 1) * (f.y > 0 ? -1.0f : 1.0f), f);   /* looking straight up or down */
    r.Normalize();
    Vector3 u = Vector3::Cross(f, r);
    /* matrix with columns r,u,f -> quaternion */
    float m00 = r.x, m01 = u.x, m02 = f.x, m10 = r.y, m11 = u.y, m12 = f.y, m20 = r.z, m21 = u.z, m22 = f.z;
    float tr = m00 + m11 + m22;
    Quaternion q;
    if (tr > 0) { float s = sqrtf(tr + 1) * 2; q.w = 0.25f * s; q.x = (m21 - m12) / s; q.y = (m02 - m20) / s; q.z = (m10 - m01) / s; }
    else if (m00 > m11 && m00 > m22) { float s = sqrtf(1 + m00 - m11 - m22) * 2; q.w = (m21 - m12) / s; q.x = 0.25f * s; q.y = (m01 + m10) / s; q.z = (m02 + m20) / s; }
    else if (m11 > m22) { float s = sqrtf(1 + m11 - m00 - m22) * 2; q.w = (m02 - m20) / s; q.x = (m01 + m10) / s; q.y = 0.25f * s; q.z = (m12 + m21) / s; }
    else { float s = sqrtf(1 + m22 - m00 - m11) * 2; q.w = (m10 - m01) / s; q.x = (m02 + m20) / s; q.y = (m12 + m21) / s; q.z = 0.25f * s; }
    q.normalize();
    return q;
}

Quaternion Quaternion::Slerp(const Quaternion &a, const Quaternion &b0, float t)
{
    t = Mathf::Clamp01(t);
    Quaternion b = b0;
    float d = Dot(a, b);
    if (d < 0) { d = -d; b = Quaternion(-b.x, -b.y, -b.z, -b.w); }
    float wa, wb;
    if (d > 0.9995f) { wa = 1 - t; wb = t; }
    else { float th = acosf(d), s = sinf(th); wa = sinf((1 - t) * th) / s; wb = sinf(t * th) / s; }
    Quaternion r(a.x * wa + b.x * wb, a.y * wa + b.y * wb, a.z * wa + b.z * wb, a.w * wa + b.w * wb);
    r.normalize();
    return r;
}

Quaternion Quaternion::Lerp(const Quaternion &a, const Quaternion &b, float t)
{
    t = Mathf::Clamp01(t);
    float s = Dot(a, b) < 0 ? -1.0f : 1.0f;
    Quaternion r(a.x + (b.x * s - a.x) * t, a.y + (b.y * s - a.y) * t, a.z + (b.z * s - a.z) * t, a.w + (b.w * s - a.w) * t);
    r.normalize();
    return r;
}

float Quaternion::Angle(const Quaternion &a, const Quaternion &b)
{
    float d = fabsf(Dot(a, b));
    if (d > 1) d = 1;
    return acosf(d) * 2 * RAD2DEG;
}

Matrix4x4 Matrix4x4::TRS(const Vector3 &t, const Quaternion &q, const Vector3 &s)
{
    /* the columns q * (s.x, 0, 0) etc. written out: the same values without the products with 0 */
    float x2 = q.x * 2, y2 = q.y * 2, z2 = q.z * 2, xx = q.x * x2, yy = q.y * y2, zz = q.z * z2;
    float xy = q.x * y2, xz = q.x * z2, yz = q.y * z2, wx = q.w * x2, wy = q.w * y2, wz = q.w * z2;
    Matrix4x4 r;
    r.m[0][0] = (1 - (yy + zz)) * s.x; r.m[0][1] = (xy - wz) * s.y; r.m[0][2] = (xz + wy) * s.z; r.m[0][3] = t.x;
    r.m[1][0] = (xy + wz) * s.x; r.m[1][1] = (1 - (xx + zz)) * s.y; r.m[1][2] = (yz - wx) * s.z; r.m[1][3] = t.y;
    r.m[2][0] = (xz - wy) * s.x; r.m[2][1] = (yz + wx) * s.y; r.m[2][2] = (1 - (xx + yy)) * s.z; r.m[2][3] = t.z;
    r.m[3][0] = 0; r.m[3][1] = 0; r.m[3][2] = 0; r.m[3][3] = 1;
    return r;
}

bool Matrix4x4::affine() const
{
    u32 b[4]; memcpy(b, m[3], 16);
    return (b[0] << 1) == 0 && (b[1] << 1) == 0 && (b[2] << 1) == 0 && b[3] == 0x3f800000u;
}
Matrix4x4 Matrix4x4::operator*(const Matrix4x4 &o) const
{
    Matrix4x4 r;
    if (affine() && o.affine()) {           /* 36 products instead of 64, same values */
        for (int i = 0; i < 3; i++) {
            for (int j = 0; j < 3; j++) r.m[i][j] = m[i][0] * o.m[0][j] + m[i][1] * o.m[1][j] + m[i][2] * o.m[2][j];
            r.m[i][3] = m[i][0] * o.m[0][3] + m[i][1] * o.m[1][3] + m[i][2] * o.m[2][3] + m[i][3];
        }
        r.m[3][0] = 0; r.m[3][1] = 0; r.m[3][2] = 0; r.m[3][3] = 1;
        return r;
    }
    for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) r.m[i][j] = m[i][0] * o.m[0][j] + m[i][1] * o.m[1][j] + m[i][2] * o.m[2][j] + m[i][3] * o.m[3][j];
    return r;
}

Matrix4x4 Matrix4x4::inverseAffine() const
{
    /* general 3x3 inverse + translation */
    const float (*a)[4] = m;
    float c00 = a[1][1] * a[2][2] - a[1][2] * a[2][1], c01 = a[1][2] * a[2][0] - a[1][0] * a[2][2], c02 = a[1][0] * a[2][1] - a[1][1] * a[2][0];
    float det = a[0][0] * c00 + a[0][1] * c01 + a[0][2] * c02;
    float id = fabsf(det) > 1e-12f ? 1 / det : 0;
    Matrix4x4 r;
    r.m[0][0] = c00 * id; r.m[0][1] = (a[0][2] * a[2][1] - a[0][1] * a[2][2]) * id; r.m[0][2] = (a[0][1] * a[1][2] - a[0][2] * a[1][1]) * id;
    r.m[1][0] = c01 * id; r.m[1][1] = (a[0][0] * a[2][2] - a[0][2] * a[2][0]) * id; r.m[1][2] = (a[0][2] * a[1][0] - a[0][0] * a[1][2]) * id;
    r.m[2][0] = c02 * id; r.m[2][1] = (a[0][1] * a[2][0] - a[0][0] * a[2][1]) * id; r.m[2][2] = (a[0][0] * a[1][1] - a[0][1] * a[1][0]) * id;
    for (int i = 0; i < 3; i++) r.m[i][3] = -(r.m[i][0] * a[0][3] + r.m[i][1] * a[1][3] + r.m[i][2] * a[2][3]);
    r.m[3][0] = r.m[3][1] = r.m[3][2] = 0; r.m[3][3] = 1;
    return r;
}
