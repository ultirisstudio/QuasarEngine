const int ProbeCaptureSize = 10;
const float ProbePi = 3.14159265359;
const float ProbeBasisScales[9] = float[](0.282095, 0.488603, 0.488603, 0.488603, 1.092548, 1.092548, 0.315392, 1.092548, 0.546274);

float[9] GetProbeBasis(vec3 direction)
{
    return float[9](1.0, direction.y, direction.z, direction.x, direction.x * direction.y, direction.y * direction.z, 3.0 * direction.z * direction.z - 1.0,
                    direction.x * direction.z, direction.x * direction.x - direction.y * direction.y);
}
