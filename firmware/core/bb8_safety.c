#include "bb8_safety.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

void bb8_safety_defaults(bb8_safety_config_t* config)
{
    if (config == NULL) {
        return;
    }
    config->tilt_limit_deg = 35.0f;
    config->battery_min_v = 10.5f;
    config->comm_timeout_ms = 500u;
    config->sensor_timeout_ms = 200u;
    config->speed_limit_mps = 2.0f;
}

void bb8_safety_init(bb8_safety_t* safety, const bb8_safety_config_t* config)
{
    bb8_safety_config_t defaults;

    if (safety == NULL) {
        return;
    }
    memset(safety, 0, sizeof(*safety));
    if (config != NULL) {
        safety->config = *config;
    } else {
        bb8_safety_defaults(&defaults);
        safety->config = defaults;
    }
    safety->active_faults = BB8_FAULT_NONE;
    safety->latched_faults = BB8_FAULT_NONE;
    safety->armed = false;
}

bb8_status_t bb8_safety_arm(bb8_safety_t* safety, float pitch_deg, float battery_v)
{
    if (safety == NULL) {
        return BB8_ERR_ARG;
    }
    if (safety->latched_faults != BB8_FAULT_NONE) {
        return BB8_ERR_STATE;
    }
    if (!bb8_isfinitef(pitch_deg) || fabsf(pitch_deg) > safety->config.tilt_limit_deg) {
        return BB8_ERR_STATE;
    }
    if (!bb8_isfinitef(battery_v) || battery_v < safety->config.battery_min_v) {
        return BB8_ERR_STATE;
    }
    safety->armed = true;
    return BB8_OK;
}

void bb8_safety_disarm(bb8_safety_t* safety)
{
    if (safety == NULL) {
        return;
    }
    safety->armed = false;
}

uint32_t bb8_safety_update(bb8_safety_t* safety, uint32_t now_ms,
                           float pitch_deg, float speed_mps, float battery_v,
                           bool sensor_ok, uint32_t last_command_ms)
{
    uint32_t transient_faults = BB8_FAULT_NONE;

    if (safety == NULL) {
        return BB8_FAULT_ALL;
    }

    if (!bb8_isfinitef(pitch_deg) ||
        fabsf(pitch_deg) > safety->config.tilt_limit_deg) {
        safety->latched_faults |= (uint32_t)BB8_FAULT_TILT;
    }
    if (!bb8_isfinitef(battery_v) ||
        battery_v < safety->config.battery_min_v) {
        safety->latched_faults |= (uint32_t)BB8_FAULT_BATTERY;
    }

    if (safety->armed) {
        uint32_t elapsed = now_ms - last_command_ms;
        if (elapsed > safety->config.comm_timeout_ms) {
            transient_faults |= (uint32_t)BB8_FAULT_COMM;
        }
    }
    if (!sensor_ok) {
        transient_faults |= (uint32_t)BB8_FAULT_SENSOR;
    }
    if (!bb8_isfinitef(speed_mps) ||
        fabsf(speed_mps) > safety->config.speed_limit_mps) {
        transient_faults |= (uint32_t)BB8_FAULT_OVERSPEED;
    }

    safety->active_faults = safety->latched_faults | transient_faults;
    return safety->active_faults;
}

bb8_status_t bb8_safety_clear(bb8_safety_t* safety, uint32_t fault_mask)
{
    if (safety == NULL) {
        return BB8_ERR_ARG;
    }
    safety->latched_faults &= ~fault_mask;
    safety->active_faults &= ~fault_mask;
    return BB8_OK;
}

bool bb8_safety_motion_allowed(const bb8_safety_t* safety)
{
    if (safety == NULL) {
        return false;
    }
    return safety->armed && safety->active_faults == BB8_FAULT_NONE;
}

const char* bb8_fault_name(uint32_t fault)
{
    switch (fault) {
    case BB8_FAULT_TILT:
        return "TILT";
    case BB8_FAULT_BATTERY:
        return "BATTERY";
    case BB8_FAULT_COMM:
        return "COMM";
    case BB8_FAULT_SENSOR:
        return "SENSOR";
    case BB8_FAULT_OVERSPEED:
        return "OVERSPEED";
    default:
        return "NONE";
    }
}