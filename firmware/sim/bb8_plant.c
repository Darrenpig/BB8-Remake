#include "bb8_plant.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

void bb8_plant_defaults(bb8_plant_config_t* config)
{
    if (config == NULL) {
        return;
    }
    config->length_m = 0.5f;
    config->max_accel_mps2 = 6.0f;
    config->drag = 2.0f;
    config->motor_tau_s = 0.05f;
    config->gravity = 9.81f;
    config->yaw_gain_rad_s = 2.5f;
    config->pitch_damping = 0.2f;
    config->battery_nominal_v = 12.0f;
    config->battery_idle_drain_v_s = 0.002f;
    config->battery_full_drain_v_s = 0.020f;
}

void bb8_plant_init(bb8_plant_t* plant, const bb8_plant_config_t* config)
{
    bb8_plant_config_t defaults;

    if (plant == NULL) {
        return;
    }
    memset(plant, 0, sizeof(*plant));
    if (config != NULL) {
        plant->config = *config;
    } else {
        bb8_plant_defaults(&defaults);
        plant->config = defaults;
    }
    plant->battery_v = plant->config.battery_nominal_v;
}

void bb8_plant_step(bb8_plant_t* plant, const bb8_motor_cmd_t* command, float dt)
{
    float target_left = 0.0f;
    float target_right = 0.0f;
    float average_pwm;
    float differential_pwm;
    float accel;
    float pitch_accel;
    float battery_load;
    float drain;

    if (plant == NULL || dt <= 0.0f || !bb8_isfinitef(dt)) {
        return;
    }
    if (command != NULL) {
        target_left = bb8_clampf(command->left, -BB8_PLANT_PWM_MAX, BB8_PLANT_PWM_MAX);
        target_right = bb8_clampf(command->right, -BB8_PLANT_PWM_MAX, BB8_PLANT_PWM_MAX);
    }

    plant->motor_left += (target_left - plant->motor_left) * dt / plant->config.motor_tau_s;
    plant->motor_right += (target_right - plant->motor_right) * dt / plant->config.motor_tau_s;

    average_pwm = 0.5f * (plant->motor_left + plant->motor_right);
    differential_pwm = 0.5f * (plant->motor_left - plant->motor_right);

    accel = (average_pwm / BB8_PLANT_PWM_MAX) * plant->config.max_accel_mps2;
    accel += plant->disturbance_accel;
    plant->speed_mps += (accel - plant->config.drag * plant->speed_mps) * dt;
    plant->position_m += plant->speed_mps * dt;

    pitch_accel = (plant->config.gravity / plant->config.length_m) * sinf(plant->pitch_rad);
    pitch_accel -= (accel / plant->config.length_m) * cosf(plant->pitch_rad);
    pitch_accel -= plant->config.pitch_damping * plant->pitch_rate_rad_s;
    plant->pitch_rate_rad_s += pitch_accel * dt;
    plant->pitch_rad += plant->pitch_rate_rad_s * dt;

    plant->yaw_rate_rad_s = (differential_pwm / BB8_PLANT_PWM_MAX) * plant->config.yaw_gain_rad_s;
    plant->yaw_rad += plant->yaw_rate_rad_s * dt;

    battery_load = fabsf(average_pwm) / BB8_PLANT_PWM_MAX;
    drain = plant->config.battery_idle_drain_v_s +
            (plant->config.battery_full_drain_v_s - plant->config.battery_idle_drain_v_s) *
                battery_load;
    plant->battery_v -= drain * dt;
    if (plant->battery_v < 0.0f) {
        plant->battery_v = 0.0f;
    }

    if (plant->pitch_rad > 1.45f) {
        plant->pitch_rad = 1.45f;
        plant->pitch_rate_rad_s = 0.0f;
    } else if (plant->pitch_rad < -1.45f) {
        plant->pitch_rad = -1.45f;
        plant->pitch_rate_rad_s = 0.0f;
    }
}

void bb8_plant_reset_upright(bb8_plant_t* plant)
{
    if (plant == NULL) {
        return;
    }
    plant->pitch_rad = 0.0f;
    plant->pitch_rate_rad_s = 0.0f;
    plant->speed_mps = 0.0f;
    plant->position_m = 0.0f;
    plant->yaw_rad = 0.0f;
    plant->yaw_rate_rad_s = 0.0f;
    plant->motor_left = 0.0f;
    plant->motor_right = 0.0f;
    plant->disturbance_accel = 0.0f;
}

void bb8_plant_force_attitude(bb8_plant_t* plant, float pitch_deg, float rate_dps)
{
    if (plant == NULL || !bb8_isfinitef(pitch_deg) || !bb8_isfinitef(rate_dps)) {
        return;
    }
    plant->pitch_rad = pitch_deg * BB8_DEG_TO_RAD;
    plant->pitch_rate_rad_s = rate_dps * BB8_DEG_TO_RAD;
}

void bb8_plant_set_battery(bb8_plant_t* plant, float voltage)
{
    if (plant == NULL || !bb8_isfinitef(voltage)) {
        return;
    }
    plant->battery_v = bb8_clampf(voltage, 0.0f, 60.0f);
}