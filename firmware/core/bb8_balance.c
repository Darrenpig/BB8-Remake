#include "bb8_balance.h"

#include <math.h>
#include <stddef.h>

void bb8_balance_defaults(bb8_balance_t* balance)
{
    if (balance == NULL) {
        return;
    }
    bb8_pid_init(&balance->speed_pid, 2.96f, 0.20f, 0.0f, -12.0f, 12.0f, -10.0f, 10.0f);
    bb8_pid_init(&balance->angle_pid, 1.294f, 0.0f, 0.2457f,
                 -12.0f, 12.0f, -0.1f, 0.1f);
    balance->max_speed_mps = 1.0f;
    balance->max_accel_mps2 = 6.0f;
    balance->max_pwm = 1000.0f;
    balance->drag = 2.0f;
    balance->turn_gain_pwm = 600.0f;
    balance->angle_ref_limit_deg = 12.0f;
    balance->gravity = 9.81f;
}

void bb8_balance_reset(bb8_balance_t* balance)
{
    if (balance == NULL) {
        return;
    }
    bb8_pid_reset(&balance->speed_pid);
    bb8_pid_reset(&balance->angle_pid);
}

bb8_status_t bb8_balance_set_angle_gains(bb8_balance_t* balance, float kp, float kd)
{
    if (balance == NULL) {
        return BB8_ERR_ARG;
    }
    if (!bb8_isfinitef(kp) || !bb8_isfinitef(kd) || kp < 0.0f || kp > 10.0f ||
        kd < 0.0f || kd > 5.0f) {
        return BB8_ERR_RANGE;
    }
    bb8_pid_set_gains(&balance->angle_pid, kp, 0.0f, kd);
    return BB8_OK;
}

bb8_status_t bb8_balance_set_speed_gains(bb8_balance_t* balance, float kp, float ki)
{
    if (balance == NULL) {
        return BB8_ERR_ARG;
    }
    if (!bb8_isfinitef(kp) || !bb8_isfinitef(ki) || kp < 0.0f || kp > 20.0f ||
        ki < 0.0f || ki > 10.0f) {
        return BB8_ERR_RANGE;
    }
    bb8_pid_set_gains(&balance->speed_pid, kp, ki, 0.0f);
    return BB8_OK;
}

bb8_status_t bb8_balance_set_turn_gain(bb8_balance_t* balance, float gain)
{
    if (balance == NULL) {
        return BB8_ERR_ARG;
    }
    if (!bb8_isfinitef(gain) || gain < 0.0f || gain > 1000.0f) {
        return BB8_ERR_RANGE;
    }
    balance->turn_gain_pwm = gain;
    return BB8_OK;
}

bb8_motor_cmd_t bb8_balance_update(bb8_balance_t* balance, const bb8_motion_t* motion,
                                   int throttle, int turn, float dt)
{
    bb8_motor_cmd_t command;
    float target_speed;
    float feedforward_accel;
    float feedforward_angle_deg;
    float speed_correction_deg;
    float angle_ref_deg;
    float angle_correction_accel;
    float pwm;
    float turn_diff;

    command.left = 0.0f;
    command.right = 0.0f;
    command.accel_cmd = 0.0f;
    command.target_speed_mps = 0.0f;
    command.angle_ref_deg = 0.0f;

    if (balance == NULL || motion == NULL || dt <= 0.0f || !bb8_isfinitef(dt)) {
        return command;
    }
    if (!bb8_isfinitef(motion->pitch_deg) || !bb8_isfinitef(motion->gyro_dps) ||
        !bb8_isfinitef(motion->speed_mps)) {
        return command;
    }

    throttle = bb8_clampi(throttle, -100, 100);
    turn = bb8_clampi(turn, -100, 100);
    target_speed = ((float)throttle / 100.0f) * balance->max_speed_mps;

    feedforward_accel = balance->drag * target_speed;
    feedforward_angle_deg = atanf(feedforward_accel / balance->gravity) * BB8_RAD_TO_DEG;

    speed_correction_deg = bb8_pid_step(&balance->speed_pid,
                                        target_speed - motion->speed_mps, 0.0f, dt);
    angle_ref_deg = feedforward_angle_deg + speed_correction_deg;
    angle_ref_deg = bb8_clampf(angle_ref_deg,
                               -balance->angle_ref_limit_deg,
                               balance->angle_ref_limit_deg);

    angle_correction_accel = bb8_pid_step(&balance->angle_pid,
                                          motion->pitch_deg - angle_ref_deg,
                                          motion->gyro_dps, dt);

    command.accel_cmd = feedforward_accel + angle_correction_accel;
    pwm = command.accel_cmd / balance->max_accel_mps2 * balance->max_pwm;
    pwm = bb8_clampf(pwm, -balance->max_pwm, balance->max_pwm);

    turn_diff = ((float)turn / 100.0f) * balance->turn_gain_pwm;

    command.left = bb8_clampf(pwm + turn_diff, -balance->max_pwm, balance->max_pwm);
    command.right = bb8_clampf(pwm - turn_diff, -balance->max_pwm, balance->max_pwm);
    command.target_speed_mps = target_speed;
    command.angle_ref_deg = angle_ref_deg;
    return command;
}