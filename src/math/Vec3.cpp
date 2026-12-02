#include "Vec3.h"
#include <cmath>

namespace Math
{
    float Vec3::LengthSquared() const
    {
        return (x * x) + (y * y) + (z * z);
    }

    float Vec3::Length() const
    {
        return std::sqrt(LengthSquared());
    }

    float Vec3::EuclideanNorm(float x, float y, float z)
    {
        return std::sqrt((x * x) + (y * y) + (z * z));
    }
}
