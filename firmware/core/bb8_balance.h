#ifndef BB8_BALANCE_H
#define BB8_BALANCE_H

#include "bb8_pid.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    bb8_pid_t speed_pid;
    bb8_pid_t angle_pid;
    float max_speed_mps;
    float max_accel_mps2;
    float max_pwm;
    float drag;
    float turn_gain_pwm;
    float angle_ref_limit_deg;
    float gravity;
} bb8_balance_t;

typedef struct {
    float pitch_deg;
    float gyro_dps;
    float speed_mps;
} bb8_motion_t;

typedef struct {
    float left;
    float right;
    float accel_cmd;
    float target_speed_mps;
    float angle_ref_deg;
} bb8_motor_cmd_t;

void bb8_balance_defaults(bb8_balance_t* balance);
void bb8_balance_reset(bb8_balance_t* balance);
bb8_status_t bb8_balance_set_angle_gains(bb8_balance_t* balance, float kp, float kd);
bb8_status_t bb8_balance_set_speed_gains(bb8_balance_t* balance, float kp, float ki);
bb8_status_t bb8_balance_set_turn_gain(bb8_balance_t* balance, float gain);
bb8_motor_cmd_t bb8_balance_update(bb8_balance_t* balance, const bb8_motion_t* motion,
                                   int throttle, int turn, float dt);

#ifdef __cplusplus
}
#endif

#endif