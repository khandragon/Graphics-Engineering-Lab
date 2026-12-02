#pragma once

namespace Math
{
    struct Vec3
    {
        float x = 0.0f;
        float y = 0.0f;
        float z = 0.0f;

        float LengthSquared() const;
        float Length() const;
        static float EuclideanNorm(float x, float y, float z);
    };
}
