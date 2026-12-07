#ifndef BB8_PLANT_H
#define BB8_PLANT_H

#include "bb8_balance.h"

#ifdef __cplusplus
extern "C" {
#endif

#define BB8_PLANT_PWM_MAX 1000.0f

typedef struct {
    float length_m;
    float max_accel_mps2;
    float drag;
    float motor_tau_s;
    float gravity;
    float yaw_gain_rad_s;
    float pitch_damping;
    float battery_nominal_v;
    float battery_idle_drain_v_s;
    float battery_full_drain_v_s;
} bb8_plant_config_t;

typedef struct {
    bb8_plant_config_t config;
    float pitch_rad;
    float pitch_rate_rad_s;
    float speed_mps;
    float position_m;
    float yaw_rad;
    float yaw_rate_rad_s;
    float battery_v;
    float motor_left;
    float motor_right;
    float disturbance_accel;
} bb8_plant_t;

void bb8_plant_defaults(bb8_plant_config_t* config);
void bb8_plant_init(bb8_plant_t* plant, const bb8_plant_config_t* config);
void bb8_plant_step(bb8_plant_t* plant, const bb8_motor_cmd_t* command, float dt);
void bb8_plant_reset_upright(bb8_plant_t* plant);
void bb8_plant_force_attitude(bb8_plant_t* plant, float pitch_deg, float rate_dps);
void bb8_plant_set_battery(bb8_plant_t* plant, float voltage);

#ifdef __cplusplus
}
#endif

#endif