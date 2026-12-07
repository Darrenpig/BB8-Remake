#if defined(_MSC_VER)
#define _CRT_SECURE_NO_WARNINGS
#endif

#include "bb8_app.h"
#include "bb8_plant.h"
#include "bb8_protocol.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DEMO_MAX_CHECKS 16
#define DEMO_DT 0.005f
#define DEMO_END_MS 11500u

#define CHECK_SEND(expression)                                                            \
    do {                                                                                  \
        if ((expression) != BB8_OK) {                                                     \
            printf("error: failed to build protocol frame\n");                             \
            return 2;                                                                     \
        }                                                                                 \
    } while (0)

typedef struct {
    const char* name;
    bool pass;
} demo_check_t;

typedef struct {
    demo_check_t checks[DEMO_MAX_CHECKS];
    int check_count;
    int failed;
} demo_checks_t;

static void add_check(demo_checks_t* checks, const char* name, bool pass)
{
    if (checks->check_count >= DEMO_MAX_CHECKS) {
        return;
    }
    checks->checks[checks->check_count].name = name;
    checks->checks[checks->check_count].pass = pass;
    checks->check_count++;
    if (!pass) {
        checks->failed++;
    }
}

static bb8_status_t send_frame(bb8_app_t* app, const bb8_frame_t* frame, uint32_t now_ms)
{
    return bb8_app_rx_bytes(app, (const uint8_t*)frame->data, frame->len, now_ms);
}

static const char* phase_name(uint32_t t_ms)
{
    if (t_ms < 1000u) {
        return "boot";
    }
    if (t_ms < 3000u) {
        return "idle";
    }
    if (t_ms < 5000u) {
        return "drive";
    }
    if (t_ms < 6000u) {
        return "turn";
    }
    if (t_ms < 7000u) {
        return "stop";
    }
    if (t_ms < 7200u) {
        return "disturbance";
    }
    if (t_ms < 8000u) {
        return "recover";
    }
    if (t_ms < 8200u) {
        return "tilt_fault";
    }
    if (t_ms < 9000u) {
        return "rearm";
    }
    if (t_ms < 9200u) {
        return "battery_fault";
    }
    if (t_ms < 10000u) {
        return "recover2";
    }
    if (t_ms < 10700u) {
        return "comm_loss";
    }
    return "resume";
}

static int run_scenario(const char* csv_path, const char* json_path)
{
    bb8_app_t app;
    bb8_app_config_t config;
    bb8_plant_t plant;
    bb8_plant_config_t plant_config;
    bb8_sensors_t sensors;
    bb8_app_output_t output;
    bb8_frame_t frame;
    FILE* csv = NULL;
    demo_checks_t checks;
    uint32_t t_ms;
    uint32_t telemetry_count = 0u;
    float max_pitch_normal = 0.0f;
    float speed_sum = 0.0f;
    uint32_t speed_samples = 0u;
    float pitch_after_disturbance = 0.0f;
    float motor_after_rearm = 0.0f;
    uint32_t tilt_fault_at = 0u;
    uint32_t battery_fault_at = 0u;
    uint32_t comm_fault_at = 0u;
    float tilt_motor_at_fault = 0.0f;
    float battery_motor_at_fault = 0.0f;
    float comm_motor_at_fault = 0.0f;
    bool comm_cleared = false;
    bool telemetry_seen = false;
    int i;

    memset(&checks, 0, sizeof(checks));
    bb8_app_defaults(&config);
    config.telemetry_period_ms = 200u;
    bb8_app_init(&app, &config);
    bb8_plant_defaults(&plant_config);
    bb8_plant_init(&plant, &plant_config);

    if (csv_path != NULL) {
        csv = fopen(csv_path, "w");
        if (csv == NULL) {
            printf("error: cannot open csv path %s\n", csv_path);
            return 2;
        }
        fprintf(csv, "t_ms,phase,mode,armed,fault,pitch_deg,gyro_dps,speed_mps,"
                     "pwm_left,pwm_right,battery_v,throttle,turn\n");
    }

    for (t_ms = 0u; t_ms <= DEMO_END_MS; t_ms += 5u) {
        if (t_ms == 0u) {
            CHECK_SEND(bb8_protocol_build_stop(true, &frame));
            (void)send_frame(&app, &frame, t_ms);
            CHECK_SEND(bb8_protocol_build_auto(true, false, &frame));
            (void)send_frame(&app, &frame, t_ms);
        }

        if ((t_ms % 100u) == 0u) {
            if (t_ms == 8200u || t_ms == 9300u) {
                CHECK_SEND(bb8_protocol_build_clear(0xFFFFFFFFu, true, &frame));
                (void)send_frame(&app, &frame, t_ms);
            }
            if (t_ms == 1000u || t_ms == 8200u || t_ms == 9300u) {
                CHECK_SEND(bb8_protocol_build_arm(true, &frame));
                (void)send_frame(&app, &frame, t_ms);
            }

            if (t_ms >= 1000u && t_ms < 3000u) {
                CHECK_SEND(bb8_protocol_build_stop(true, &frame));
                (void)send_frame(&app, &frame, t_ms);
            } else if (t_ms >= 3000u && t_ms < 5000u) {
                CHECK_SEND(bb8_protocol_build_drive(40, 0, true, &frame));
                (void)send_frame(&app, &frame, t_ms);
            } else if (t_ms >= 5000u && t_ms < 6000u) {
                CHECK_SEND(bb8_protocol_build_drive(20, 30, true, &frame));
                (void)send_frame(&app, &frame, t_ms);
            } else if (t_ms >= 6000u && t_ms < 8200u) {
                CHECK_SEND(bb8_protocol_build_stop(true, &frame));
                (void)send_frame(&app, &frame, t_ms);
            } else if (t_ms >= 8200u && t_ms < 8800u) {
                CHECK_SEND(bb8_protocol_build_drive(20, 0, true, &frame));
                (void)send_frame(&app, &frame, t_ms);
            } else if (t_ms >= 8800u && t_ms < 10000u) {
                CHECK_SEND(bb8_protocol_build_stop(true, &frame));
                (void)send_frame(&app, &frame, t_ms);
            } else if (t_ms >= 10000u && t_ms < 10700u) {
                /* Intentionally silent to exercise the command timeout. */
            } else if (t_ms >= 10700u && t_ms < 11000u) {
                CHECK_SEND(bb8_protocol_build_stop(true, &frame));
                (void)send_frame(&app, &frame, t_ms);
            } else if (t_ms >= 11000u) {
                CHECK_SEND(bb8_protocol_build_drive(20, 0, true, &frame));
                (void)send_frame(&app, &frame, t_ms);
            }
        }

        if (t_ms == 7000u) {
            plant.disturbance_accel = 4.0f;
        } else if (t_ms == 7100u) {
            plant.disturbance_accel = 0.0f;
        } else if (t_ms == 8000u) {
            bb8_plant_force_attitude(&plant, 50.0f, 0.0f);
        } else if (t_ms == 8100u) {
            bb8_plant_reset_upright(&plant);
        } else if (t_ms == 9000u) {
            bb8_plant_set_battery(&plant, 10.0f);
        } else if (t_ms == 9200u) {
            bb8_plant_set_battery(&plant, 12.0f);
        }

        sensors = (bb8_sensors_t){0};
        sensors.pitch_deg = plant.pitch_rad * BB8_RAD_TO_DEG;
        sensors.gyro_dps = plant.pitch_rate_rad_s * BB8_RAD_TO_DEG;
        sensors.speed_left_mps = plant.speed_mps;
        sensors.speed_right_mps = plant.speed_mps;
        sensors.battery_v = plant.battery_v;
        sensors.distance_mm = 500.0f;
        sensors.sensor_ok = true;

        output = bb8_app_step(&app, &sensors, t_ms, DEMO_DT);
        if (output.tx_ready) {
            telemetry_count++;
            telemetry_seen = true;
        }

        if (t_ms > 1000u && t_ms < 7000u) {
            float pitch = fabsf(sensors.pitch_deg);
            if (pitch > max_pitch_normal) {
                max_pitch_normal = pitch;
            }
        }
        if (t_ms >= 4000u && t_ms < 5000u) {
            speed_sum += plant.speed_mps;
            speed_samples++;
        }
        if (t_ms == 7500u) {
            pitch_after_disturbance = fabsf(sensors.pitch_deg);
        }
        if (t_ms == 8500u) {
            motor_after_rearm = fabsf(output.motors.left) + fabsf(output.motors.right);
        }
        if ((output.faults & BB8_FAULT_TILT) != 0u && tilt_fault_at == 0u) {
            tilt_fault_at = t_ms;
            tilt_motor_at_fault = fabsf(output.motors.left) + fabsf(output.motors.right);
        }
        if ((output.faults & BB8_FAULT_BATTERY) != 0u && battery_fault_at == 0u) {
            battery_fault_at = t_ms;
            battery_motor_at_fault = fabsf(output.motors.left) + fabsf(output.motors.right);
        }
        if ((output.faults & BB8_FAULT_COMM) != 0u && comm_fault_at == 0u) {
            comm_fault_at = t_ms;
            comm_motor_at_fault = fabsf(output.motors.left) + fabsf(output.motors.right);
        }
        if (t_ms >= 10710u && (output.faults & BB8_FAULT_COMM) == 0u &&
            app.safety.armed) {
            comm_cleared = true;
        }

        if (csv != NULL && (t_ms % 10u) == 0u) {
            fprintf(csv,
                    "%lu,%s,%u,%d,%lu,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%d,%d\n",
                    (unsigned long)t_ms, phase_name(t_ms), (unsigned int)output.mode,
                    output.armed ? 1 : 0, (unsigned long)output.faults,
                    (double)sensors.pitch_deg, (double)sensors.gyro_dps,
                    (double)plant.speed_mps, (double)output.motors.left,
                    (double)output.motors.right, (double)plant.battery_v,
                    (int)app.drive_throttle, (int)app.drive_turn);
        }

        bb8_plant_step(&plant, &output.motors, DEMO_DT);
    }

    if (csv != NULL) {
        fclose(csv);
    }

    {
        float average_speed = speed_samples > 0u ? speed_sum / (float)speed_samples : 0.0f;

        add_check(&checks, "telemetry_stream_alive", telemetry_seen && telemetry_count > 20u);
        add_check(&checks, "drive_tracks_speed", average_speed > 0.25f);
        add_check(&checks, "upright_during_drive", max_pitch_normal < 25.0f);
        add_check(&checks, "disturbance_recovered", pitch_after_disturbance < 10.0f);
        add_check(&checks, "tilt_fault_latched", tilt_fault_at != 0u);
        add_check(&checks, "tilt_stops_motors", tilt_fault_at != 0u && tilt_motor_at_fault < 0.001f);
        add_check(&checks, "battery_fault_latched", battery_fault_at != 0u);
        add_check(&checks, "battery_stops_motors", battery_fault_at != 0u && battery_motor_at_fault < 0.001f);
        add_check(&checks, "comm_stops_motors", comm_fault_at != 0u && comm_motor_at_fault < 0.001f);
        add_check(&checks, "rearm_motion_restored", motor_after_rearm > 1.0f);
        add_check(&checks, "comm_fault_detected", comm_fault_at != 0u);
        add_check(&checks, "comm_fault_cleared", comm_cleared);
        add_check(&checks, "no_nan_values",
                  bb8_isfinitef(plant.speed_mps) && bb8_isfinitef(plant.pitch_rad) &&
                      bb8_isfinitef(plant.battery_v));

        if (json_path != NULL) {
            FILE* json = fopen(json_path, "w");
            if (json == NULL) {
                printf("error: cannot open json path %s\n", json_path);
                return 2;
            }
            fprintf(json, "{\n  \"result\": \"%s\",\n", checks.failed == 0 ? "PASS" : "FAIL");
            fprintf(json, "  \"checks\": [\n");
            for (i = 0; i < checks.check_count; ++i) {
                fprintf(json, "    {\"name\": \"%s\", \"pass\": %s}%s\n",
                        checks.checks[i].name,
                        checks.checks[i].pass ? "true" : "false",
                        i + 1 < checks.check_count ? "," : "");
            }
            fprintf(json, "  ],\n");
            fprintf(json,
                    "  \"metrics\": {\"average_drive_speed_mps\": %.3f, "
                    "\"max_pitch_normal_deg\": %.3f, "
                    "\"pitch_after_disturbance_deg\": %.3f, "
                    "\"speed_final_mps\": %.3f, \"position_m\": %.3f, "
                    "\"telemetry_frames\": %lu, \"tilt_fault_at_ms\": %lu, "
                    "\"battery_fault_at_ms\": %lu, \"comm_fault_at_ms\": %lu, "
                    "\"tilt_motor_at_fault\": %.3f, \"battery_motor_at_fault\": %.3f, "
                    "\"comm_motor_at_fault\": %.3f}\n",
                    (double)average_speed, (double)max_pitch_normal,
                    (double)pitch_after_disturbance, (double)plant.speed_mps,
                    (double)plant.position_m, (unsigned long)telemetry_count,
                    (unsigned long)tilt_fault_at, (unsigned long)battery_fault_at,
                    (unsigned long)comm_fault_at, (double)tilt_motor_at_fault,
                    (double)battery_motor_at_fault, (double)comm_motor_at_fault);
            fprintf(json, "}\n");
            fclose(json);
        }

        printf("BB8 host scenario\n");
        printf("  average speed (4-5 s): %.3f m/s\n", (double)average_speed);
        printf("  max pitch (normal):    %.3f deg\n", (double)max_pitch_normal);
        printf("  pitch after kick:      %.3f deg\n", (double)pitch_after_disturbance);
        printf("  final position:        %.3f m\n", (double)plant.position_m);
        printf("  telemetry frames:      %lu\n", (unsigned long)telemetry_count);
        printf("  tilt fault at:         %lu ms\n", (unsigned long)tilt_fault_at);
        printf("  battery fault at:      %lu ms\n", (unsigned long)battery_fault_at);
        printf("  comm fault at:         %lu ms\n", (unsigned long)comm_fault_at);
        for (i = 0; i < checks.check_count; ++i) {
            printf("  [%s] %s\n", checks.checks[i].pass ? "PASS" : "FAIL",
                   checks.checks[i].name);
        }
    }

    return checks.failed == 0 ? 0 : 1;
}

static int run_decode(const char* text)
{
    bb8_parser_t parser;
    bb8_frame_t frame;
    bb8_command_t command;
    bb8_status_t status = BB8_IN_PROGRESS;
    size_t i;
    size_t len;

    if (text == NULL) {
        return 2;
    }
    len = strlen(text);
    bb8_parser_init(&parser);
    for (i = 0u; i < len; ++i) {
        status = bb8_parser_feed(&parser, (uint8_t)text[i], &frame);
    }
    if (status != BB8_OK) {
        printf("error: incomplete frame (%d)\n", (int)status);
        return 2;
    }
    status = bb8_protocol_decode(&frame, &command);
    if (status != BB8_OK) {
        printf("error: decode failed (%d)\n", (int)status);
        return 2;
    }

    printf("ok drive=%d stop=%d throttle=%d turn=%d mode=%u has_mode=%d "
           "auto=%d has_auto=%d pid_get=%d pid_reset=%d pid_set=%d "
           "legacy_pid_ignored=%d clear=%d arm=%d cal=%d\n",
           command.has_drive ? 1 : 0, command.has_stop ? 1 : 0,
           (int)command.throttle, (int)command.turn, (unsigned int)command.mode,
           command.has_mode ? 1 : 0, command.auto_report ? 1 : 0,
           command.has_auto ? 1 : 0, command.pid_get ? 1 : 0,
           command.pid_reset ? 1 : 0, command.pid_set ? 1 : 0,
           command.legacy_pid_ignored ? 1 : 0, command.clear_faults ? 1 : 0,
           command.arm ? 1 : 0, command.has_calibration ? 1 : 0);
    return 0;
}

int main(int argc, char** argv)
{
    const char* csv_path = NULL;
    const char* json_path = NULL;
    const char* decode_text = NULL;
    int i;

    for (i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--decode") == 0 && i + 1 < argc) {
            decode_text = argv[++i];
        } else if (strcmp(argv[i], "--csv") == 0 && i + 1 < argc) {
            csv_path = argv[++i];
        } else if (strcmp(argv[i], "--json") == 0 && i + 1 < argc) {
            json_path = argv[++i];
        } else if (strcmp(argv[i], "--help") == 0) {
            printf("usage: bb8_demo [--decode FRAME] [--csv PATH] [--json PATH]\n");
            return 0;
        } else {
            printf("unknown argument: %s\n", argv[i]);
            return 2;
        }
    }

    if (decode_text != NULL) {
        return run_decode(decode_text);
    }
    return run_scenario(csv_path, json_path);
}