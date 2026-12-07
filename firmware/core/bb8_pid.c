#include "bb8_pid.h"

#include <stddef.h>

void bb8_pid_init(bb8_pid_t* pid, float kp, float ki, float kd,
                  float out_min, float out_max,
                  float integral_min, float integral_max)
{
    if (pid == NULL) {
        return;
    }
    pid->kp = kp;
    pid->ki = ki;
    pid->kd = kd;
    pid->out_min = out_min;
    pid->out_max = out_max;
    pid->integral_min = integral_min;
    pid->integral_max = integral_max;
    pid->integral = 0.0f;
    pid->last_output = 0.0f;
}

void bb8_pid_reset(bb8_pid_t* pid)
{
    if (pid == NULL) {
        return;
    }
    pid->integral = 0.0f;
    pid->last_output = 0.0f;
}

void bb8_pid_set_gains(bb8_pid_t* pid, float kp, float ki, float kd)
{
    if (pid == NULL) {
        return;
    }
    pid->kp = kp;
    pid->ki = ki;
    pid->kd = kd;
}

void bb8_pid_set_limits(bb8_pid_t* pid, float out_min, float out_max,
                        float integral_min, float integral_max)
{
    if (pid == NULL) {
        return;
    }
    pid->out_min = out_min;
    pid->out_max = out_max;
    pid->integral_min = integral_min;
    pid->integral_max = integral_max;
    pid->integral = bb8_clampf(pid->integral, integral_min, integral_max);
}

float bb8_pid_step(bb8_pid_t* pid, float error, float rate, float dt)
{
    float candidate_integral;
    float output;

    if (pid == NULL || !bb8_isfinitef(error) || !bb8_isfinitef(rate) || !bb8_isfinitef(dt)) {
        return 0.0f;
    }
    if (dt <= 0.0f) {
        return pid->last_output;
    }

    candidate_integral = pid->integral + error * dt;
    candidate_integral = bb8_clampf(candidate_integral, pid->integral_min, pid->integral_max);

    output = pid->kp * error + pid->ki * candidate_integral + pid->kd * rate;

    if (output > pid->out_max && error > 0.0f) {
        candidate_integral = pid->integral;
        output = pid->kp * error + pid->ki * candidate_integral + pid->kd * rate;
    } else if (output < pid->out_min && error < 0.0f) {
        candidate_integral = pid->integral;
        output = pid->kp * error + pid->ki * candidate_integral + pid->kd * rate;
    }

    pid->integral = candidate_integral;
    output = bb8_clampf(output, pid->out_min, pid->out_max);
    pid->last_output = output;
    return output;
}