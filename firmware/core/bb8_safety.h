#ifndef BB8_SAFETY_H
#define BB8_SAFETY_H

#include "bb8_types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    BB8_FAULT_NONE = 0,
    BB8_FAULT_TILT = 1u << 0,
    BB8_FAULT_BATTERY = 1u << 1,
    BB8_FAULT_COMM = 1u << 2,
    BB8_FAULT_SENSOR = 1u << 3,
    BB8_FAULT_OVERSPEED = 1u << 4
} bb8_fault_t;

#define BB8_FAULT_ALL 0xFFFFFFFFu

typedef struct {
    float tilt_limit_deg;
    float battery_min_v;
    uint32_t comm_timeout_ms;
    uint32_t sensor_timeout_ms;
    float speed_limit_mps;
} bb8_safety_config_t;

typedef struct {
    bb8_safety_config_t config;
    uint32_t active_faults;
    uint32_t latched_faults;
    bool armed;
} bb8_safety_t;

void bb8_safety_defaults(bb8_safety_config_t* config);
void bb8_safety_init(bb8_safety_t* safety, const bb8_safety_config_t* config);
bb8_status_t bb8_safety_arm(bb8_safety_t* safety, float pitch_deg, float battery_v);
void bb8_safety_disarm(bb8_safety_t* safety);
uint32_t bb8_safety_update(bb8_safety_t* safety, uint32_t now_ms,
                           float pitch_deg, float speed_mps, float battery_v,
                           bool sensor_ok, uint32_t last_command_ms);
bb8_status_t bb8_safety_clear(bb8_safety_t* safety, uint32_t fault_mask);
bool bb8_safety_motion_allowed(const bb8_safety_t* safety);
const char* bb8_fault_name(uint32_t fault);

#ifdef __cplusplus
}
#endif

#endif