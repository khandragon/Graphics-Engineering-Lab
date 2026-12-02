#include "math/Vec3.h"
#include <cmath>
#include <iostream>
#include <string_view>

namespace
{
    constexpr float kEpsilon = 1e-5f;
    int g_failures = 0;

    void ExpectNear(float actual, float expected, std::string_view testName)
    {
        if (std::abs(actual - expected) > kEpsilon)
        {
            std::cerr << "[FAIL] " << testName
                      << " | Expected: " << expected
                      << ", Actual: " << actual << "\n";
            ++g_failures;
        }
    }

    void TestZeroVector()
    {
        Math::Vec3 zero{}; // Default initialized to (0, 0, 0)
        ExpectNear(zero.LengthSquared(), 0.0f, "Zero vector LengthSquared");
        ExpectNear(zero.Length(), 0.0f, "Zero vector Length");
        ExpectNear(Math::Vec3::EuclideanNorm(0.0f, 0.0f, 0.0f), 0.0f, "Zero vector EuclideanNorm");
    }

    void TestUnitVectors()
    {
        Math::Vec3 right{1.0f, 0.0f, 0.0f};
        Math::Vec3 up{0.0f, 1.0f, 0.0f};
        Math::Vec3 forward{0.0f, 0.0f, 1.0f};

        ExpectNear(right.LengthSquared(), 1.0f, "Right unit vector LengthSquared");
        ExpectNear(up.Length(), 1.0f, "Up unit vector Length");
        ExpectNear(forward.Length(), 1.0f, "Forward unit vector Length");
    }

    void Test3DAndNegativeComponents()
    {
        Math::Vec3 v{-2.0f, 3.0f, -6.0f};

        ExpectNear(v.LengthSquared(), 49.0f, "Negative 3D vector LengthSquared");
        ExpectNear(v.Length(), 7.0f, "Negative 3D vector Length");
        ExpectNear(Math::Vec3::EuclideanNorm(-2.0f, 3.0f, -6.0f), 7.0f, "Negative 3D EuclideanNorm");
    }

    void TestConsistency()
    {
        Math::Vec3 v{1.25f, -4.5f, 8.75f};
        float memberLen = v.Length();
        float staticNorm = Math::Vec3::EuclideanNorm(v.x, v.y, v.z);

        ExpectNear(memberLen, staticNorm, "Member Length() matches static EuclideanNorm()");
        ExpectNear(memberLen * memberLen, v.LengthSquared(), "Length()^2 matches LengthSquared()");
    }
}

int main()
{
    TestZeroVector();
    TestUnitVectors();
    Test3DAndNegativeComponents();
    TestConsistency();

    if (g_failures > 0)
    {
        std::cerr << "\n[SUMMARY] " << g_failures << " test(s) failed.\n";
        return 1; // Non-zero exit code tells CTest the test suite failed
    }

    std::cout << "[PASS] All Vec3 math tests succeeded!\n";
    return 0;
}
