#ifndef BB8_TYPES_H
#define BB8_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define BB8_PI_F 3.14159265358979323846f
#define BB8_DEG_TO_RAD (BB8_PI_F / 180.0f)
#define BB8_RAD_TO_DEG (180.0f / BB8_PI_F)

typedef enum {
    BB8_OK = 0,
    BB8_IN_PROGRESS = 1,
    BB8_ERR_ARG = -1,
    BB8_ERR_FORMAT = -2,
    BB8_ERR_RANGE = -3,
    BB8_ERR_CHECKSUM = -4,
    BB8_ERR_OVERFLOW = -5,
    BB8_ERR_STATE = -6
} bb8_status_t;

static inline float bb8_clampf(float value, float low, float high)
{
    if (value < low) {
        return low;
    }
    if (value > high) {
        return high;
    }
    return value;
}

static inline int bb8_clampi(int value, int low, int high)
{
    if (value < low) {
        return low;
    }
    if (value > high) {
        return high;
    }
    return value;
}

static inline bool bb8_isfinitef(float value)
{
    return (value == value) && (value < 1.0e30f) && (value > -1.0e30f);
}

#ifdef __cplusplus
}
#endif

#endif