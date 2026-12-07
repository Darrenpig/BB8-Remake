#include "bb8_app.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

void bb8_app_defaults(bb8_app_config_t* config)
{
    if (config == NULL) {
        return;
    }
    config->tilt_limit_deg = 35.0f;
    config->battery_min_v = 10.5f;
    config->comm_timeout_ms = 500u;
    config->sensor_timeout_ms = 200u;
    config->speed_limit_mps = 2.0f;
    config->mid_angle_deg = 0.0f;
    config->telemetry_period_ms = 1000u;
    config->telemetry_crc = true;
    config->telemetry_legacy = false;
}

static void apply_command(bb8_app_t* app, const bb8_command_t* command, uint32_t now_ms)
{
    app->last_command_ms = now_ms;

    if (command->has_drive) {
        app->drive_throttle = command->throttle;
        app->drive_turn = command->turn;
    }
    if (command->has_stop) {
        app->drive_throttle = 0;
        app->drive_turn = 0;
    }
    if (command->has_auto) {
        app->auto_report = command->auto_report;
    }
    if (command->has_mode) {
        (void)bb8_mode_manager_set(&app->mode, command->mode);
    }
    if (command->has_calibration) {
        app->config.mid_angle_deg = command->mid_angle_deg;
    }
    if (command->pid_set) {
        (void)bb8_balance_set_angle_gains(&app->balance, command->pid_ap, command->pid_ad);
        (void)bb8_balance_set_speed_gains(&app->balance, command->pid_vp, command->pid_vi);
        (void)bb8_balance_set_turn_gain(&app->balance, command->pid_tp);
    }
    if (command->pid_get) {
        app->pid_get_pending = true;
    }
    if (command->pid_reset) {
        bb8_balance_defaults(&app->balance);
        app->pid_reset_pending = true;
    }
    if (command->clear_faults) {
        (void)bb8_safety_clear(&app->safety, command->clear_fault_mask);
    }
    if (command->arm) {
        app->pending_arm = true;
        app->arm_response_pending = true;
    }
}

void bb8_app_init(bb8_app_t* app, const bb8_app_config_t* config)
{
    bb8_app_config_t defaults;
    bb8_safety_config_t safety_config;

    if (app == NULL) {
        return;
    }
    memset(app, 0, sizeof(*app));
    if (config != NULL) {
        app->config = *config;
    } else {
        bb8_app_defaults(&defaults);
        app->config = defaults;
    }

    bb8_parser_init(&app->parser);
    safety_config.tilt_limit_deg = app->config.tilt_limit_deg;
    safety_config.battery_min_v = app->config.battery_min_v;
    safety_config.comm_timeout_ms = app->config.comm_timeout_ms;
    safety_config.sensor_timeout_ms = app->config.sensor_timeout_ms;
    safety_config.speed_limit_mps = app->config.speed_limit_mps;
    bb8_safety_init(&app->safety, &safety_config);
    bb8_balance_defaults(&app->balance);
    bb8_mode_manager_init(&app->mode, (uint8_t)BB8_MODE_NORMAL);

    app->drive_throttle = 0;
    app->drive_turn = 0;
    app->last_command_ms = 0u;
    app->last_telemetry_ms = 0u;
    app->auto_report = false;
    app->pending_arm = false;
    app->arm_response_pending = false;
    app->pid_get_pending = false;
    app->pid_reset_pending = false;
    app->last_arm_status = BB8_OK;
    app->initialized = true;
}

bb8_status_t bb8_app_rx_byte(bb8_app_t* app, uint8_t byte, uint32_t now_ms)
{
    bb8_frame_t frame;
    bb8_command_t command;
    bb8_status_t status;

    if (app == NULL || !app->initialized) {
        return BB8_ERR_ARG;
    }

    status = bb8_parser_feed(&app->parser, byte, &frame);
    if (status != BB8_OK) {
        return status;
    }

    status = bb8_protocol_decode(&frame, &command);
    if (status != BB8_OK) {
        return status;
    }

    apply_command(app, &command, now_ms);
    return BB8_OK;
}

bb8_status_t bb8_app_rx_bytes(bb8_app_t* app, const uint8_t* data, size_t length, uint32_t now_ms)
{
    size_t i;
    bool applied = false;
    bb8_status_t last = BB8_IN_PROGRESS;

    if (app == NULL || data == NULL) {
        return BB8_ERR_ARG;
    }
    for (i = 0u; i < length; ++i) {
        last = bb8_app_rx_byte(app, data[i], now_ms);
        if (last == BB8_OK) {
            applied = true;
        } else if (last != BB8_IN_PROGRESS) {
            return last;
        }
    }
    return applied ? BB8_OK : last;
}

static void encode_pid_report(const bb8_app_t* app, char* out, size_t capacity)
{
    (void)snprintf(out, capacity, "$AP%.2f,AD%.2f,VP%.2f,VI%.2f,TP%.2f,TD%.2f#",
                   (double)app->balance.angle_pid.kp,
                   (double)app->balance.angle_pid.kd,
                   (double)app->balance.speed_pid.kp,
                   (double)app->balance.speed_pid.ki,
                   (double)app->balance.turn_gain_pwm,
                   0.0);
}

bb8_app_output_t bb8_app_step(bb8_app_t* app, const bb8_sensors_t* sensors,
                              uint32_t now_ms, float dt)
{
    bb8_app_output_t output;
    bb8_sensors_t zero_sensors;
    float pitch_deg;
    float speed_mps;
    float max_speed;
    float battery_v;
    bool sensor_ok;
    int throttle;
    int turn;

    memset(&output, 0, sizeof(output));
    memset(&zero_sensors, 0, sizeof(zero_sensors));
    if (app == NULL || !app->initialized) {
        return output;
    }
    if (sensors == NULL) {
        sensors = &zero_sensors;
        zero_sensors.sensor_ok = false;
    }

    pitch_deg = sensors->pitch_deg - app->config.mid_angle_deg;
    speed_mps = 0.5f * (sensors->speed_left_mps + sensors->speed_right_mps);
    max_speed = fmaxf(fabsf(sensors->speed_left_mps), fabsf(sensors->speed_right_mps));
    battery_v = sensors->battery_v;
    sensor_ok = sensors->sensor_ok;

    if (app->pending_arm) {
        app->last_arm_status = bb8_safety_arm(&app->safety, pitch_deg, battery_v);
        app->pending_arm = false;
    }

    output.faults = bb8_safety_update(&app->safety, now_ms, pitch_deg, max_speed,
                                      battery_v, sensor_ok, app->last_command_ms);
    output.motion_allowed = bb8_safety_motion_allowed(&app->safety);
    output.armed = app->safety.armed;
    output.mode = app->mode.current;

    if (output.motion_allowed) {
        if (app->mode.current == (uint8_t)BB8_MODE_NORMAL) {
            throttle = app->drive_throttle;
            turn = app->drive_turn;
        } else {
            throttle = 0;
            turn = 0;
        }
        {
            bb8_motion_t motion;
            motion.pitch_deg = pitch_deg;
            motion.gyro_dps = sensors->gyro_dps;
            motion.speed_mps = speed_mps;
            output.motors = bb8_balance_update(&app->balance, &motion, throttle, turn, dt);
        }
    } else {
        output.motors.left = 0.0f;
        output.motors.right = 0.0f;
        bb8_balance_reset(&app->balance);
    }

    if (app->pid_get_pending) {
        encode_pid_report(app, output.tx, sizeof(output.tx));
        output.tx_ready = true;
        app->pid_get_pending = false;
    } else if (app->pid_reset_pending) {
        (void)snprintf(output.tx, sizeof(output.tx), "$OK#");
        output.tx_ready = true;
        app->pid_reset_pending = false;
    } else if (app->arm_response_pending) {
        (void)snprintf(output.tx, sizeof(output.tx), "%s",
                       app->last_arm_status == BB8_OK ? "$OK#" : "$ERR,ARM#");
        output.tx_ready = true;
        app->arm_response_pending = false;
    } else if (app->auto_report &&
               (uint32_t)(now_ms - app->last_telemetry_ms) >= app->config.telemetry_period_ms) {
        bb8_telemetry_t telemetry;
        bb8_status_t status;
        memset(&telemetry, 0, sizeof(telemetry));
        telemetry.pitch_deg = pitch_deg;
        telemetry.gyro_dps = sensors->gyro_dps;
        telemetry.speed_left_mps = sensors->speed_left_mps;
        telemetry.speed_right_mps = sensors->speed_right_mps;
        telemetry.battery_v = battery_v;
        telemetry.distance_mm = sensors->distance_mm;
        telemetry.acceleration_g = 0.0f;
        telemetry.faults = output.faults;
        telemetry.mode = output.mode;
        telemetry.armed = output.armed;

        if (app->config.telemetry_legacy) {
            status = bb8_protocol_encode_legacy(&telemetry, output.tx, sizeof(output.tx));
        } else {
            status = bb8_protocol_encode_telemetry(&telemetry, app->config.telemetry_crc,
                                                   output.tx, sizeof(output.tx));
        }
        if (status == BB8_OK) {
            output.tx_ready = true;
        }
        app->last_telemetry_ms = now_ms;
    }

    return output;
}

void bb8_app_disarm(bb8_app_t* app)
{
    if (app == NULL) {
        return;
    }
    bb8_safety_disarm(&app->safety);
    app->drive_throttle = 0;
    app->drive_turn = 0;
    app->pending_arm = false;
    app->arm_response_pending = false;
}