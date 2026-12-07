#ifndef BB8_APP_H
#define BB8_APP_H

#include "bb8_balance.h"
#include "bb8_mode.h"
#include "bb8_protocol.h"
#include "bb8_safety.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    float tilt_limit_deg;
    float battery_min_v;
    uint32_t comm_timeout_ms;
    uint32_t sensor_timeout_ms;
    float speed_limit_mps;
    float mid_angle_deg;
    uint32_t telemetry_period_ms;
    bool telemetry_crc;
    bool telemetry_legacy;
} bb8_app_config_t;

typedef struct {
    bb8_app_config_t config;
    bb8_parser_t parser;
    bb8_safety_t safety;
    bb8_balance_t balance;
    bb8_mode_manager_t mode;
    int8_t drive_throttle;
    int8_t drive_turn;
    uint32_t last_command_ms;
    uint32_t last_telemetry_ms;
    bool auto_report;
    bool pending_arm;
    bool arm_response_pending;
    bool pid_get_pending;
    bool pid_reset_pending;
    bool initialized;
    bb8_status_t last_arm_status;
} bb8_app_t;

typedef struct {
    float pitch_deg;
    float gyro_dps;
    float speed_left_mps;
    float speed_right_mps;
    float battery_v;
    float distance_mm;
    bool sensor_ok;
} bb8_sensors_t;

typedef struct {
    bb8_motor_cmd_t motors;
    bool motion_allowed;
    bool armed;
    uint8_t mode;
    uint32_t faults;
    char tx[BB8_TELEMETRY_MAX];
    bool tx_ready;
} bb8_app_output_t;

void bb8_app_defaults(bb8_app_config_t* config);
void bb8_app_init(bb8_app_t* app, const bb8_app_config_t* config);
bb8_status_t bb8_app_rx_byte(bb8_app_t* app, uint8_t byte, uint32_t now_ms);
bb8_status_t bb8_app_rx_bytes(bb8_app_t* app, const uint8_t* data, size_t length, uint32_t now_ms);
bb8_app_output_t bb8_app_step(bb8_app_t* app, const bb8_sensors_t* sensors,
                              uint32_t now_ms, float dt);
void bb8_app_disarm(bb8_app_t* app);

#ifdef __cplusplus
}
#endif

#endif