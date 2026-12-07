#include "bb8_app.h"
#include "bb8_balance.h"
#include "bb8_mode.h"
#include "bb8_pid.h"
#include "bb8_plant.h"
#include "bb8_protocol.h"
#include "bb8_safety.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_failures = 0;
static int g_checks = 0;

#define CHECK(condition)                                                                  \
    do {                                                                                  \
        g_checks++;                                                                       \
        if (!(condition)) {                                                               \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition);                   \
            g_failures++;                                                                 \
        }                                                                                 \
    } while (0)

#define CHECK_NEAR(actual, expected, tolerance)                                           \
    do {                                                                                  \
        double check_actual = (double)(actual);                                           \
        double check_expected = (double)(expected);                                       \
        double check_tolerance = (double)(tolerance);                                     \
        g_checks++;                                                                       \
        if (fabs(check_actual - check_expected) > check_tolerance) {                      \
            printf("FAIL %s:%d: %s = %.4f, expected %.4f +/- %.4f\n", __FILE__, __LINE__, \
                   #actual, check_actual, check_expected, check_tolerance);                \
            g_failures++;                                                                 \
        }                                                                                 \
    } while (0)

static bb8_status_t feed_app(bb8_app_t* app, const bb8_frame_t* frame, uint32_t now_ms)
{
    uint8_t i;
    bb8_status_t status = BB8_IN_PROGRESS;

    for (i = 0u; i < frame->len; ++i) {
        status = bb8_app_rx_byte(app, (uint8_t)frame->data[i], now_ms);
        if (status != BB8_IN_PROGRESS && status != BB8_OK) {
            return status;
        }
    }
    return status;
}

static bb8_sensors_t sensors_from_plant(const bb8_plant_t* plant)
{
    bb8_sensors_t sensors;
    memset(&sensors, 0, sizeof(sensors));
    sensors.pitch_deg = plant->pitch_rad * BB8_RAD_TO_DEG;
    sensors.gyro_dps = plant->pitch_rate_rad_s * BB8_RAD_TO_DEG;
    sensors.speed_left_mps = plant->speed_mps;
    sensors.speed_right_mps = plant->speed_mps;
    sensors.battery_v = plant->battery_v;
    sensors.distance_mm = 500.0f;
    sensors.sensor_ok = true;
    return sensors;
}

static void test_crc(void)
{
    const char* vector = "123456789";
    CHECK(bb8_crc8((const uint8_t*)vector, 9u) == 0xF4u);
}

static void test_parser_and_drive(void)
{
    bb8_frame_t frame;
    bb8_frame_t parsed;
    bb8_command_t command;
    bb8_parser_t parser;
    uint8_t i;
    bb8_status_t status = BB8_IN_PROGRESS;

    memset(&parsed, 0, sizeof(parsed));
    CHECK(bb8_protocol_build_drive(40, -20, true, &frame) == BB8_OK);
    CHECK(frame.data[0] == '$');
    CHECK(frame.data[frame.len - 1u] == '#');
    CHECK(strchr(frame.data, '*') != NULL);

    bb8_parser_init(&parser);
    for (i = 0u; i < frame.len; ++i) {
        status = bb8_parser_feed(&parser, (uint8_t)frame.data[i], &parsed);
    }
    CHECK(status == BB8_OK);
    CHECK(parsed.len == frame.len);
    CHECK(bb8_protocol_decode(&parsed, &command) == BB8_OK);
    CHECK(command.has_drive);
    CHECK(command.throttle == 40);
    CHECK(command.turn == -20);
}

static void test_legacy_protocol(void)
{
    bb8_parser_t parser;
    bb8_frame_t frame;
    bb8_command_t command;
    const char* forward_right = "$1,2,0,0,0,0,0#";
    const char* get_pid = "$0,0,1,2,0,0,0#";
    const char* invalid = "$9,0,0,0,0,0,0#";
    const char* pid_write = "$1,0,0,0,1,0,0,AP23.5,AD85.0#";
    uint8_t i;
    bb8_status_t status = BB8_IN_PROGRESS;

    bb8_parser_init(&parser);
    for (i = 0u; forward_right[i] != '\0'; ++i) {
        status = bb8_parser_feed(&parser, (uint8_t)forward_right[i], &frame);
    }
    CHECK(status == BB8_OK);
    CHECK(bb8_protocol_decode(&frame, &command) == BB8_OK);
    CHECK(command.throttle == 60);
    CHECK(command.turn == 60);

    bb8_parser_init(&parser);
    for (i = 0u; get_pid[i] != '\0'; ++i) {
        status = bb8_parser_feed(&parser, (uint8_t)get_pid[i], &frame);
    }
    CHECK(status == BB8_OK);
    CHECK(bb8_protocol_decode(&frame, &command) == BB8_OK);
    CHECK(command.pid_get);
    CHECK(command.has_auto);
    CHECK(!command.auto_report);

    bb8_parser_init(&parser);
    for (i = 0u; invalid[i] != '\0'; ++i) {
        status = bb8_parser_feed(&parser, (uint8_t)invalid[i], &frame);
    }
    CHECK(status == BB8_OK);
    CHECK(bb8_protocol_decode(&frame, &command) == BB8_ERR_RANGE);

    bb8_parser_init(&parser);
    for (i = 0u; pid_write[i] != '\0'; ++i) {
        status = bb8_parser_feed(&parser, (uint8_t)pid_write[i], &frame);
    }
    CHECK(status == BB8_OK);
    CHECK(bb8_protocol_decode(&frame, &command) == BB8_OK);
    CHECK(command.legacy_pid_ignored);
    CHECK(!command.pid_set);
}

static void test_new_protocol(void)
{
    bb8_parser_t parser;
    bb8_frame_t frame;
    bb8_command_t command;
    const char* mode = "$CMD,MODE,3#";
    const char* auto_on = "$CMD,AUTO,1#";
    const char* clear = "$CMD,CLEAR#";
    const char* arm = "$CMD,ARM#";
    const char* set_pid = "$CMD,SETPID,AP=1.294,AD=0.246,VP=2.96,VI=0.2,TP=600,TD=0#";
    const char* incomplete_pid = "$CMD,SETPID,AP=1.294#";
    const char* bad_throttle = "$CMD,DRIVE,THR=101#";
    uint8_t i;
    bb8_status_t status = BB8_IN_PROGRESS;

    bb8_parser_init(&parser);
    for (i = 0u; mode[i] != '\0'; ++i) {
        status = bb8_parser_feed(&parser, (uint8_t)mode[i], &frame);
    }
    CHECK(status == BB8_OK);
    CHECK(bb8_protocol_decode(&frame, &command) == BB8_OK);
    CHECK(command.has_mode);
    CHECK(command.mode == 3u);

    bb8_parser_init(&parser);
    for (i = 0u; auto_on[i] != '\0'; ++i) {
        status = bb8_parser_feed(&parser, (uint8_t)auto_on[i], &frame);
    }
    CHECK(status == BB8_OK);
    CHECK(bb8_protocol_decode(&frame, &command) == BB8_OK);
    CHECK(command.has_auto);
    CHECK(command.auto_report);

    bb8_parser_init(&parser);
    for (i = 0u; clear[i] != '\0'; ++i) {
        status = bb8_parser_feed(&parser, (uint8_t)clear[i], &frame);
    }
    CHECK(status == BB8_OK);
    CHECK(bb8_protocol_decode(&frame, &command) == BB8_OK);
    CHECK(command.clear_faults);
    CHECK(command.clear_fault_mask == 0xFFFFFFFFu);

    bb8_parser_init(&parser);
    for (i = 0u; arm[i] != '\0'; ++i) {
        status = bb8_parser_feed(&parser, (uint8_t)arm[i], &frame);
    }
    CHECK(status == BB8_OK);
    CHECK(bb8_protocol_decode(&frame, &command) == BB8_OK);
    CHECK(command.arm);

    bb8_parser_init(&parser);
    for (i = 0u; set_pid[i] != '\0'; ++i) {
        status = bb8_parser_feed(&parser, (uint8_t)set_pid[i], &frame);
    }
    CHECK(status == BB8_OK);
    CHECK(bb8_protocol_decode(&frame, &command) == BB8_OK);
    CHECK(command.pid_set);
    CHECK_NEAR(command.pid_ap, 1.294, 0.001);
    CHECK_NEAR(command.pid_tp, 600.0, 0.001);

    bb8_parser_init(&parser);
    for (i = 0u; incomplete_pid[i] != '\0'; ++i) {
        status = bb8_parser_feed(&parser, (uint8_t)incomplete_pid[i], &frame);
    }
    CHECK(status == BB8_OK);
    CHECK(bb8_protocol_decode(&frame, &command) == BB8_ERR_FORMAT);

    bb8_parser_init(&parser);
    for (i = 0u; bad_throttle[i] != '\0'; ++i) {
        status = bb8_parser_feed(&parser, (uint8_t)bad_throttle[i], &frame);
    }
    CHECK(status == BB8_OK);
    CHECK(bb8_protocol_decode(&frame, &command) == BB8_ERR_RANGE);
}

static void test_checksum_rejection(void)
{
    bb8_frame_t frame;
    bb8_command_t command;

    CHECK(bb8_protocol_build_drive(10, 0, true, &frame) == BB8_OK);
    frame.data[5] = (char)(frame.data[5] + 1);
    CHECK(bb8_protocol_decode(&frame, &command) == BB8_ERR_CHECKSUM);
}

static void test_parser_overflow(void)
{
    bb8_parser_t parser;
    bb8_frame_t frame;
    bb8_frame_t parsed;
    bb8_command_t command;
    uint8_t i;
    bb8_status_t status = BB8_IN_PROGRESS;

    bb8_parser_init(&parser);
    CHECK(bb8_parser_feed(&parser, (uint8_t)'$', &parsed) == BB8_IN_PROGRESS);
    for (i = 0u; i < 180u; ++i) {
        status = bb8_parser_feed(&parser, (uint8_t)'A', &parsed);
        if (status == BB8_ERR_OVERFLOW) {
            break;
        }
    }
    CHECK(status == BB8_ERR_OVERFLOW);
    CHECK(bb8_protocol_build_drive(1, 1, false, &frame) == BB8_OK);
    for (i = 0u; i < frame.len; ++i) {
        status = bb8_parser_feed(&parser, (uint8_t)frame.data[i], &parsed);
    }
    CHECK(status == BB8_OK);
    CHECK(bb8_protocol_decode(&parsed, &command) == BB8_OK);
}

static void test_telemetry(void)
{
    bb8_telemetry_t telemetry;
    char legacy[BB8_TELEMETRY_MAX];
    char modern[BB8_TELEMETRY_MAX];
    const char* star;

    memset(&telemetry, 0, sizeof(telemetry));
    telemetry.pitch_deg = 1.25f;
    telemetry.gyro_dps = -2.5f;
    telemetry.speed_left_mps = 0.4f;
    telemetry.speed_right_mps = 0.35f;
    telemetry.battery_v = 11.8f;
    telemetry.distance_mm = 320.0f;
    telemetry.faults = 0u;
    telemetry.mode = 0u;
    telemetry.armed = true;

    CHECK(bb8_protocol_encode_legacy(&telemetry, legacy, sizeof(legacy)) == BB8_OK);
    CHECK(strncmp(legacy, "$LV0.40,RV0.35", 14u) == 0);
    CHECK(legacy[strlen(legacy) - 1u] == '#');

    CHECK(bb8_protocol_encode_telemetry(&telemetry, true, modern, sizeof(modern)) == BB8_OK);
    CHECK(modern[0] == '$');
    CHECK(modern[strlen(modern) - 1u] == '#');
    star = strchr(modern, '*');
    CHECK(star != NULL);
    if (star != NULL) {
        char hex[3];
        unsigned long expected;
        unsigned long actual;
        hex[0] = star[1];
        hex[1] = star[2];
        hex[2] = '\0';
        expected = strtoul(hex, NULL, 16);
        actual = (unsigned long)bb8_crc8((const uint8_t*)modern + 1u, (size_t)(star - modern - 1));
        CHECK(expected == actual);
    }
}

static void test_pid(void)
{
    bb8_pid_t pid;
    int i;

    bb8_pid_init(&pid, 1.0f, 0.0f, 0.0f, -10.0f, 10.0f, -5.0f, 5.0f);
    CHECK_NEAR(bb8_pid_step(&pid, 100.0f, 0.0f, 0.01f), 10.0, 0.001);
    CHECK_NEAR(bb8_pid_step(&pid, 0.0f, 0.0f, 0.01f), 0.0, 0.001);

    bb8_pid_init(&pid, 0.0f, 1.0f, 0.0f, -10.0f, 10.0f, -5.0f, 5.0f);
    for (i = 0; i < 100; ++i) {
        (void)bb8_pid_step(&pid, 100.0f, 0.0f, 0.01f);
    }
    CHECK_NEAR(pid.integral, 5.0, 0.01);

    bb8_pid_init(&pid, 0.0f, 0.0f, 2.0f, -10.0f, 10.0f, -5.0f, 5.0f);
    CHECK_NEAR(bb8_pid_step(&pid, 0.0f, 3.0f, 0.01f), 6.0, 0.001);
}

static void test_safety(void)
{
    bb8_safety_config_t config;
    bb8_safety_t safety;
    uint32_t faults;

    bb8_safety_defaults(&config);
    bb8_safety_init(&safety, &config);
    CHECK(bb8_safety_arm(&safety, 0.0f, 12.0f) == BB8_OK);
    CHECK(bb8_safety_motion_allowed(&safety));

    faults = bb8_safety_update(&safety, 1000u, 40.0f, 0.0f, 12.0f, true, 900u);
    CHECK((faults & BB8_FAULT_TILT) != 0u);
    CHECK(!bb8_safety_motion_allowed(&safety));

    faults = bb8_safety_update(&safety, 1000u, 0.0f, 0.0f, 12.0f, true, 900u);
    CHECK((faults & BB8_FAULT_TILT) != 0u);
    CHECK(bb8_safety_clear(&safety, BB8_FAULT_TILT) == BB8_OK);
    faults = bb8_safety_update(&safety, 1000u, 0.0f, 0.0f, 12.0f, true, 900u);
    CHECK((faults & BB8_FAULT_TILT) == 0u);

    faults = bb8_safety_update(&safety, 1000u, 0.0f, 0.0f, 10.0f, true, 900u);
    CHECK((faults & BB8_FAULT_BATTERY) != 0u);
    CHECK(bb8_safety_clear(&safety, BB8_FAULT_ALL) == BB8_OK);
    faults = bb8_safety_update(&safety, 1000u, 0.0f, 0.0f, 12.0f, true, 900u);
    CHECK((faults & BB8_FAULT_BATTERY) == 0u);

    faults = bb8_safety_update(&safety, 1600u, 0.0f, 0.0f, 12.0f, true, 1000u);
    CHECK((faults & BB8_FAULT_COMM) != 0u);
    faults = bb8_safety_update(&safety, 1600u, 0.0f, 0.0f, 12.0f, true, 1500u);
    CHECK((faults & BB8_FAULT_COMM) == 0u);

    faults = bb8_safety_update(&safety, 1600u, 0.0f, 0.0f, 12.0f, false, 1550u);
    CHECK((faults & BB8_FAULT_SENSOR) != 0u);
    faults = bb8_safety_update(&safety, 1600u, 0.0f, 0.0f, 12.0f, true, 1550u);
    CHECK((faults & BB8_FAULT_SENSOR) == 0u);

    faults = bb8_safety_update(&safety, 1600u, 0.0f, 3.0f, 12.0f, true, 1550u);
    CHECK((faults & BB8_FAULT_OVERSPEED) != 0u);
    faults = bb8_safety_update(&safety, 1600u, 0.0f, 0.0f, 12.0f, true, 1550u);
    CHECK((faults & BB8_FAULT_OVERSPEED) == 0u);

    bb8_safety_disarm(&safety);
    CHECK(!bb8_safety_motion_allowed(&safety));
    CHECK(bb8_safety_arm(&safety, 40.0f, 12.0f) == BB8_ERR_STATE);
}

static void test_mode(void)
{
    bb8_mode_manager_t manager;

    CHECK(bb8_mode_valid((uint8_t)BB8_MODE_NORMAL));
    CHECK(bb8_mode_valid((uint8_t)(BB8_MODE_COUNT - 1)));
    CHECK(!bb8_mode_valid((uint8_t)BB8_MODE_COUNT));
    CHECK(strcmp(bb8_mode_name((uint8_t)BB8_MODE_NORMAL), "NORMAL") == 0);

    bb8_mode_manager_init(&manager, (uint8_t)BB8_MODE_NORMAL);
    CHECK(manager.current == (uint8_t)BB8_MODE_NORMAL);
    CHECK(bb8_mode_manager_set(&manager, 5u) == BB8_OK);
    CHECK(manager.current == 5u);
    CHECK(bb8_mode_manager_next(&manager) == BB8_OK);
    CHECK(manager.current == 6u);
    CHECK(bb8_mode_manager_previous(&manager) == BB8_OK);
    CHECK(manager.current == 5u);
    CHECK(bb8_mode_manager_set(&manager, (uint8_t)BB8_MODE_COUNT) == BB8_ERR_RANGE);
}

static void test_balance(void)
{
    bb8_balance_t balance;
    bb8_motion_t motion;
    bb8_motor_cmd_t command;

    bb8_balance_defaults(&balance);
    memset(&motion, 0, sizeof(motion));
    command = bb8_balance_update(&balance, &motion, 0, 0, 0.005f);
    CHECK_NEAR(command.left, 0.0, 1.0);
    CHECK_NEAR(command.right, 0.0, 1.0);

    bb8_balance_reset(&balance);
    motion.pitch_deg = 5.0f;
    command = bb8_balance_update(&balance, &motion, 0, 0, 0.005f);
    CHECK(command.left > 10.0f);
    CHECK(command.right > 10.0f);
    CHECK(command.left <= 1000.0f);
    CHECK(command.right <= 1000.0f);

    bb8_balance_reset(&balance);
    memset(&motion, 0, sizeof(motion));
    command = bb8_balance_update(&balance, &motion, 50, 0, 0.005f);
    CHECK_NEAR(command.target_speed_mps, 0.5, 0.001);

    bb8_balance_reset(&balance);
    command = bb8_balance_update(&balance, &motion, 0, 50, 0.005f);
    CHECK(command.left > command.right);
    CHECK_NEAR(command.left, 300.0, 0.1);
    CHECK_NEAR(command.right, -300.0, 0.1);

    bb8_balance_reset(&balance);
    motion.pitch_deg = 60.0f;
    command = bb8_balance_update(&balance, &motion, 0, 0, 0.005f);
    CHECK(command.left <= 1000.0f);
    CHECK(command.right <= 1000.0f);
}

static void test_app_commands_and_telemetry(void)
{
    bb8_app_t app;
    bb8_app_config_t config;
    bb8_app_output_t output;
    bb8_sensors_t sensors;
    bb8_frame_t frame;

    bb8_app_defaults(&config);
    config.telemetry_period_ms = 100u;
    bb8_app_init(&app, &config);

    memset(&sensors, 0, sizeof(sensors));
    sensors.battery_v = 12.0f;
    sensors.sensor_ok = true;

    CHECK(bb8_protocol_build_arm(false, &frame) == BB8_OK);
    CHECK(feed_app(&app, &frame, 0u) == BB8_OK);
    output = bb8_app_step(&app, &sensors, 0u, 0.005f);
    CHECK(output.armed);
    CHECK(output.motion_allowed);
    CHECK(output.tx_ready);
    CHECK(strcmp(output.tx, "$OK#") == 0);

    CHECK(bb8_protocol_build_drive(40, 0, true, &frame) == BB8_OK);
    CHECK(feed_app(&app, &frame, 100u) == BB8_OK);
    output = bb8_app_step(&app, &sensors, 100u, 0.005f);
    CHECK(fabs(output.motors.left) + fabs(output.motors.right) > 0.1f);

    CHECK(bb8_protocol_build_auto(true, false, &frame) == BB8_OK);
    CHECK(feed_app(&app, &frame, 200u) == BB8_OK);
    output = bb8_app_step(&app, &sensors, 1000u, 0.005f);
    CHECK(output.tx_ready);
    CHECK(strncmp(output.tx, "$T,", 3u) == 0);
    CHECK(strstr(output.tx, "ARM=1") != NULL);

    CHECK(bb8_protocol_build_mode(3u, false, &frame) == BB8_OK);
    CHECK(feed_app(&app, &frame, 1100u) == BB8_OK);
    output = bb8_app_step(&app, &sensors, 1100u, 0.005f);
    CHECK(output.mode == 3u);

    CHECK(bb8_protocol_build_get_pid(false, &frame) == BB8_OK);
    CHECK(feed_app(&app, &frame, 1200u) == BB8_OK);
    output = bb8_app_step(&app, &sensors, 1200u, 0.005f);
    CHECK(output.tx_ready);
    CHECK(strncmp(output.tx, "$AP", 3u) == 0);

    CHECK(bb8_protocol_build_reset_pid(false, &frame) == BB8_OK);
    CHECK(feed_app(&app, &frame, 1300u) == BB8_OK);
    output = bb8_app_step(&app, &sensors, 1300u, 0.005f);
    CHECK(output.tx_ready);
    CHECK(strcmp(output.tx, "$OK#") == 0);
}

static void test_closed_loop_and_faults(void)
{
    bb8_app_t app;
    bb8_app_config_t config;
    bb8_plant_t plant;
    bb8_plant_config_t plant_config;
    bb8_frame_t frame;
    bb8_app_output_t output;
    bb8_sensors_t sensors;
    uint32_t t_ms;
    float max_pitch = 0.0f;
    bool telemetry_seen = false;

    bb8_app_defaults(&config);
    config.telemetry_period_ms = 100u;
    bb8_app_init(&app, &config);
    bb8_plant_defaults(&plant_config);
    bb8_plant_init(&plant, &plant_config);

    CHECK(bb8_protocol_build_arm(false, &frame) == BB8_OK);
    (void)feed_app(&app, &frame, 0u);
    CHECK(bb8_protocol_build_auto(true, false, &frame) == BB8_OK);
    (void)feed_app(&app, &frame, 0u);

    for (t_ms = 0u; t_ms <= 6000u; t_ms += 5u) {
        if ((t_ms % 100u) == 0u) {
            CHECK(bb8_protocol_build_drive(40, 0, true, &frame) == BB8_OK);
            (void)feed_app(&app, &frame, t_ms);
        }
        sensors = sensors_from_plant(&plant);
        output = bb8_app_step(&app, &sensors, t_ms, 0.005f);
        if (output.tx_ready) {
            telemetry_seen = true;
        }
        if (t_ms > 1000u && t_ms < 5500u) {
            float pitch = fabsf(sensors.pitch_deg);
            if (pitch > max_pitch) {
                max_pitch = pitch;
            }
        }
        bb8_plant_step(&plant, &output.motors, 0.005f);
    }

    CHECK(telemetry_seen);
    CHECK(max_pitch < 20.0f);
    CHECK(plant.speed_mps > 0.2f);

    bb8_plant_force_attitude(&plant, 50.0f, 0.0f);
    sensors = sensors_from_plant(&plant);
    output = bb8_app_step(&app, &sensors, 6010u, 0.005f);
    CHECK((output.faults & BB8_FAULT_TILT) != 0u);
    CHECK(!output.motion_allowed);
    CHECK_NEAR(output.motors.left, 0.0, 0.001);
    CHECK_NEAR(output.motors.right, 0.0, 0.001);

    bb8_plant_reset_upright(&plant);
    CHECK(bb8_protocol_build_clear(0xFFFFFFFFu, false, &frame) == BB8_OK);
    (void)feed_app(&app, &frame, 6100u);
    CHECK(bb8_protocol_build_arm(false, &frame) == BB8_OK);
    (void)feed_app(&app, &frame, 6100u);
    sensors = sensors_from_plant(&plant);
    output = bb8_app_step(&app, &sensors, 6110u, 0.005f);
    CHECK(output.motion_allowed);

    bb8_plant_set_battery(&plant, 10.0f);
    sensors = sensors_from_plant(&plant);
    output = bb8_app_step(&app, &sensors, 6200u, 0.005f);
    CHECK((output.faults & BB8_FAULT_BATTERY) != 0u);
    CHECK(!output.motion_allowed);

    bb8_plant_set_battery(&plant, 12.0f);
    CHECK(bb8_protocol_build_clear(0xFFFFFFFFu, false, &frame) == BB8_OK);
    (void)feed_app(&app, &frame, 6300u);
    sensors = sensors_from_plant(&plant);
    output = bb8_app_step(&app, &sensors, 6310u, 0.005f);
    CHECK(output.motion_allowed);
}

int main(void)
{
    test_crc();
    test_parser_and_drive();
    test_legacy_protocol();
    test_new_protocol();
    test_checksum_rejection();
    test_parser_overflow();
    test_telemetry();
    test_pid();
    test_safety();
    test_mode();
    test_balance();
    test_app_commands_and_telemetry();
    test_closed_loop_and_faults();

    printf("checks: %d, failures: %d\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}