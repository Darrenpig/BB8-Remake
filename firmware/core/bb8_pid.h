#ifndef BB8_PID_H
#define BB8_PID_H

#include "bb8_types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    float kp;
    float ki;
    float kd;
    float out_min;
    float out_max;
    float integral_min;
    float integral_max;
    float integral;
    float last_output;
} bb8_pid_t;

void bb8_pid_init(bb8_pid_t* pid, float kp, float ki, float kd,
                  float out_min, float out_max,
                  float integral_min, float integral_max);
void bb8_pid_reset(bb8_pid_t* pid);
void bb8_pid_set_gains(bb8_pid_t* pid, float kp, float ki, float kd);
void bb8_pid_set_limits(bb8_pid_t* pid, float out_min, float out_max,
                        float integral_min, float integral_max);
float bb8_pid_step(bb8_pid_t* pid, float error, float rate, float dt);

#ifdef __cplusplus
}
#endif

#endif