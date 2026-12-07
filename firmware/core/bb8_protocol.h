#ifndef BB8_PROTOCOL_H
#define BB8_PROTOCOL_H

#include "bb8_types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define BB8_FRAME_MAX 95
#define BB8_TELEMETRY_MAX 160

typedef struct {
    char data[BB8_FRAME_MAX + 1];
    uint8_t len;
} bb8_frame_t;

typedef struct {
    uint8_t collecting;
    uint8_t len;
    char data[BB8_FRAME_MAX + 1];
} bb8_parser_t;

typedef struct {
    bool has_drive;
    bool has_stop;
    int8_t throttle;
    int8_t turn;

    bool pid_get;
    bool pid_reset;
    bool pid_set;
    bool legacy_pid_ignored;
    float pid_ap;
    float pid_ad;
    float pid_vp;
    float pid_vi;
    float pid_tp;
    float pid_td;

    bool has_auto;
    bool auto_report;

    bool has_mode;
    uint8_t mode;

    bool has_calibration;
    float mid_angle_deg;

    bool clear_faults;
    uint32_t clear_fault_mask;

    bool arm;
} bb8_command_t;

typedef struct {
    float pitch_deg;
    float gyro_dps;
    float speed_left_mps;
    float speed_right_mps;
    float battery_v;
    float distance_mm;
    float acceleration_g;
    uint32_t faults;
    uint8_t mode;
    bool armed;
} bb8_telemetry_t;

uint8_t bb8_crc8(const uint8_t* data, size_t len);

void bb8_parser_init(bb8_parser_t* parser);
bb8_status_t bb8_parser_feed(bb8_parser_t* parser, uint8_t byte, bb8_frame_t* frame);

bb8_status_t bb8_protocol_decode(const bb8_frame_t* frame, bb8_command_t* command);

bb8_status_t bb8_protocol_build_drive(int throttle, int turn, bool with_crc, bb8_frame_t* frame);
bb8_status_t bb8_protocol_build_stop(bool with_crc, bb8_frame_t* frame);
bb8_status_t bb8_protocol_build_mode(uint8_t mode, bool with_crc, bb8_frame_t* frame);
bb8_status_t bb8_protocol_build_auto(bool enabled, bool with_crc, bb8_frame_t* frame);
bb8_status_t bb8_protocol_build_clear(uint32_t fault_mask, bool with_crc, bb8_frame_t* frame);
bb8_status_t bb8_protocol_build_arm(bool with_crc, bb8_frame_t* frame);
bb8_status_t bb8_protocol_build_get_pid(bool with_crc, bb8_frame_t* frame);
bb8_status_t bb8_protocol_build_reset_pid(bool with_crc, bb8_frame_t* frame);
bb8_status_t bb8_protocol_build_set_pid(float ap, float ad, float vp, float vi,
                                        float tp, float td, bool with_crc, bb8_frame_t* frame);

bb8_status_t bb8_protocol_encode_legacy(const bb8_telemetry_t* telemetry,
                                        char* out, size_t capacity);
bb8_status_t bb8_protocol_encode_telemetry(const bb8_telemetry_t* telemetry, bool with_crc,
                                           char* out, size_t capacity);

#ifdef __cplusplus
}
#endif

#endif