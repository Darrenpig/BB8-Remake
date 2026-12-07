#include "bb8_protocol.h"

#include "bb8_mode.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BB8_MAX_TOKENS 24
#define BB8_FRAME_PAYLOAD_MAX (BB8_FRAME_MAX - 5)
#define BB8_FAULT_ALL 0xFFFFFFFFu

static bool is_printable_ascii(uint8_t byte)
{
    return byte >= 0x20u && byte <= 0x7Eu;
}

uint8_t bb8_crc8(const uint8_t* data, size_t len)
{
    uint8_t crc = 0u;
    size_t i;
    uint8_t bit;

    if (data == NULL) {
        return 0u;
    }
    for (i = 0u; i < len; ++i) {
        crc ^= data[i];
        for (bit = 0u; bit < 8u; ++bit) {
            if ((crc & 0x80u) != 0u) {
                crc = (uint8_t)((crc << 1) ^ 0x07u);
            } else {
                crc = (uint8_t)(crc << 1);
            }
        }
    }
    return crc;
}

void bb8_parser_init(bb8_parser_t* parser)
{
    if (parser == NULL) {
        return;
    }
    memset(parser, 0, sizeof(*parser));
}

bb8_status_t bb8_parser_feed(bb8_parser_t* parser, uint8_t byte, bb8_frame_t* frame)
{
    if (parser == NULL || frame == NULL) {
        return BB8_ERR_ARG;
    }

    if (byte == (uint8_t)'$') {
        parser->collecting = 1u;
        parser->len = 1u;
        parser->data[0] = '$';
        parser->data[1] = '\0';
        return BB8_IN_PROGRESS;
    }

    if (parser->collecting == 0u) {
        return BB8_IN_PROGRESS;
    }

    if (!is_printable_ascii(byte)) {
        parser->collecting = 0u;
        parser->len = 0u;
        parser->data[0] = '\0';
        return BB8_ERR_FORMAT;
    }

    if (byte == (uint8_t)'#') {
        if (parser->len >= (uint8_t)(BB8_FRAME_MAX - 1u)) {
            parser->collecting = 0u;
            parser->len = 0u;
            parser->data[0] = '\0';
            return BB8_ERR_OVERFLOW;
        }
        parser->data[parser->len++] = '#';
        parser->data[parser->len] = '\0';
        memcpy(frame->data, parser->data, (size_t)parser->len + 1u);
        frame->len = parser->len;
        parser->collecting = 0u;
        parser->len = 0u;
        return BB8_OK;
    }

    if (parser->len >= (uint8_t)(BB8_FRAME_MAX - 2u)) {
        parser->collecting = 0u;
        parser->len = 0u;
        parser->data[0] = '\0';
        return BB8_ERR_OVERFLOW;
    }

    parser->data[parser->len++] = (char)byte;
    parser->data[parser->len] = '\0';
    return BB8_IN_PROGRESS;
}

static char* next_token(char** cursor)
{
    char* start;
    char* comma;

    if (cursor == NULL || *cursor == NULL || **cursor == '\0') {
        return NULL;
    }
    start = *cursor;
    comma = strchr(start, ',');
    if (comma != NULL) {
        *comma = '\0';
        *cursor = comma + 1;
    } else {
        *cursor = NULL;
    }
    return start;
}

static bool parse_float_value(const char* text, float* value)
{
    char* end = NULL;
    float parsed;

    if (text == NULL || *text == '\0' || value == NULL) {
        return false;
    }
    parsed = strtof(text, &end);
    if (end == text || end == NULL || *end != '\0' || !bb8_isfinitef(parsed)) {
        return false;
    }
    *value = parsed;
    return true;
}

static bool parse_int_value(const char* text, int* value)
{
    float parsed;
    int rounded;

    if (!parse_float_value(text, &parsed)) {
        return false;
    }
    if (parsed < -2147483520.0f || parsed > 2147483520.0f) {
        return false;
    }
    rounded = (int)(parsed >= 0.0f ? parsed + 0.5f : parsed - 0.5f);
    *value = rounded;
    return true;
}

static bool key_matches(const char* token, const char* key, const char** value)
{
    size_t key_len = strlen(key);

    if (strncmp(token, key, key_len) == 0 && token[key_len] == '=') {
        *value = token + key_len + 1u;
        return true;
    }
    return false;
}

static bb8_status_t parse_clear_mask(const char* text, uint32_t* mask)
{
    if (text == NULL || *text == '\0' || strcmp(text, "ALL") == 0 ||
        strcmp(text, "FAULTS") == 0) {
        *mask = BB8_FAULT_ALL;
        return BB8_OK;
    }
    if (strcmp(text, "TILT") == 0) {
        *mask = 0x00000001u;
        return BB8_OK;
    }
    if (strcmp(text, "BATTERY") == 0) {
        *mask = 0x00000002u;
        return BB8_OK;
    }
    if (strcmp(text, "COMM") == 0) {
        *mask = 0x00000004u;
        return BB8_OK;
    }
    if (strcmp(text, "SENSOR") == 0) {
        *mask = 0x00000008u;
        return BB8_OK;
    }
    if (strcmp(text, "OVERSPEED") == 0) {
        *mask = 0x00000010u;
        return BB8_OK;
    }
    return BB8_ERR_FORMAT;
}

static bb8_status_t parse_new_command(const char* body, bb8_command_t* command)
{
    char buffer[BB8_FRAME_MAX + 1];
    char* cursor;
    char* token;
    char* verb;
    uint8_t pid_mask = 0u;
    bool any_action = false;
    bool is_drive = false;
    size_t len;

    len = strlen(body);
    if (len == 0u || len > BB8_FRAME_MAX) {
        return BB8_ERR_FORMAT;
    }
    memcpy(buffer, body, len + 1u);

    cursor = buffer;
    token = next_token(&cursor);
    if (token == NULL || strcmp(token, "CMD") != 0) {
        return BB8_ERR_FORMAT;
    }

    verb = next_token(&cursor);
    if (verb == NULL || *verb == '\0') {
        return BB8_ERR_FORMAT;
    }

    if (strcmp(verb, "DRIVE") == 0) {
        is_drive = true;
        any_action = true;
    } else if (strcmp(verb, "STOP") == 0) {
        command->has_stop = true;
        any_action = true;
    } else if (strcmp(verb, "MODE") == 0) {
        any_action = true;
    } else if (strcmp(verb, "GETPID") == 0) {
        command->pid_get = true;
        any_action = true;
    } else if (strcmp(verb, "RESETPID") == 0) {
        command->pid_reset = true;
        any_action = true;
    } else if (strcmp(verb, "SETPID") == 0) {
        any_action = true;
    } else if (strcmp(verb, "AUTO") == 0) {
        any_action = true;
    } else if (strcmp(verb, "CLEAR") == 0) {
        any_action = true;
    } else if (strcmp(verb, "ARM") == 0) {
        command->arm = true;
        any_action = true;
    } else if (strcmp(verb, "CAL") == 0) {
        any_action = true;
    } else {
        return BB8_ERR_FORMAT;
    }

    while ((token = next_token(&cursor)) != NULL) {
        const char* value = NULL;
        float numeric;

        if (*token == '\0') {
            return BB8_ERR_FORMAT;
        }
        if (strchr(token, '=') == NULL) {
            if (strcmp(verb, "MODE") == 0) {
                int parsed;
                if (!parse_int_value(token, &parsed) || !bb8_mode_valid((uint8_t)parsed)) {
                    return BB8_ERR_RANGE;
                }
                command->has_mode = true;
                command->mode = (uint8_t)parsed;
            } else if (strcmp(verb, "AUTO") == 0) {
                int parsed;
                if (!parse_int_value(token, &parsed) || (parsed != 0 && parsed != 1)) {
                    return BB8_ERR_RANGE;
                }
                command->has_auto = true;
                command->auto_report = parsed == 1;
            } else if (strcmp(verb, "CAL") == 0) {
                float parsed;
                if (!parse_float_value(token, &parsed) || parsed < -15.0f || parsed > 15.0f) {
                    return BB8_ERR_RANGE;
                }
                command->has_calibration = true;
                command->mid_angle_deg = parsed;
            } else if (strcmp(verb, "CLEAR") == 0) {
                if (parse_clear_mask(token, &command->clear_fault_mask) != BB8_OK) {
                    return BB8_ERR_FORMAT;
                }
                command->clear_faults = true;
            } else {
                return BB8_ERR_FORMAT;
            }
            continue;
        }
        if (key_matches(token, "THR", &value)) {
            int parsed;
            if (!parse_int_value(value, &parsed) || parsed < -100 || parsed > 100) {
                return BB8_ERR_RANGE;
            }
            command->throttle = (int8_t)parsed;
            if (strcmp(verb, "DRIVE") == 0) {
                command->has_drive = true;
            }
        } else if (key_matches(token, "TURN", &value)) {
            int parsed;
            if (!parse_int_value(value, &parsed) || parsed < -100 || parsed > 100) {
                return BB8_ERR_RANGE;
            }
            command->turn = (int8_t)parsed;
            if (strcmp(verb, "DRIVE") == 0) {
                command->has_drive = true;
            }
        } else if (key_matches(token, "AP", &value)) {
            if (!parse_float_value(value, &numeric) || numeric < 0.0f || numeric > 10.0f) {
                return BB8_ERR_RANGE;
            }
            command->pid_ap = numeric;
            pid_mask |= 0x01u;
        } else if (key_matches(token, "AD", &value)) {
            if (!parse_float_value(value, &numeric) || numeric < 0.0f || numeric > 5.0f) {
                return BB8_ERR_RANGE;
            }
            command->pid_ad = numeric;
            pid_mask |= 0x02u;
        } else if (key_matches(token, "VP", &value)) {
            if (!parse_float_value(value, &numeric) || numeric < 0.0f || numeric > 20.0f) {
                return BB8_ERR_RANGE;
            }
            command->pid_vp = numeric;
            pid_mask |= 0x04u;
        } else if (key_matches(token, "VI", &value)) {
            if (!parse_float_value(value, &numeric) || numeric < 0.0f || numeric > 10.0f) {
                return BB8_ERR_RANGE;
            }
            command->pid_vi = numeric;
            pid_mask |= 0x08u;
        } else if (key_matches(token, "TP", &value)) {
            if (!parse_float_value(value, &numeric) || numeric < 0.0f || numeric > 1000.0f) {
                return BB8_ERR_RANGE;
            }
            command->pid_tp = numeric;
            pid_mask |= 0x10u;
        } else if (key_matches(token, "TD", &value)) {
            if (!parse_float_value(value, &numeric) || numeric < 0.0f || numeric > 1000.0f) {
                return BB8_ERR_RANGE;
            }
            command->pid_td = numeric;
            pid_mask |= 0x20u;
        } else if (key_matches(token, "MODE", &value)) {
            int parsed;
            if (!parse_int_value(value, &parsed) || !bb8_mode_valid((uint8_t)parsed)) {
                return BB8_ERR_RANGE;
            }
            command->has_mode = true;
            command->mode = (uint8_t)parsed;
        } else if (key_matches(token, "ANG", &value)) {
            if (!parse_float_value(value, &numeric) || numeric < -15.0f || numeric > 15.0f) {
                return BB8_ERR_RANGE;
            }
            command->has_calibration = true;
            command->mid_angle_deg = numeric;
        } else if (key_matches(token, "AUTO", &value)) {
            int parsed;
            if (!parse_int_value(value, &parsed) || (parsed != 0 && parsed != 1)) {
                return BB8_ERR_RANGE;
            }
            command->has_auto = true;
            command->auto_report = parsed == 1;
        } else if (key_matches(token, "CLEAR", &value)) {
            if (parse_clear_mask(value, &command->clear_fault_mask) != BB8_OK) {
                return BB8_ERR_FORMAT;
            }
            command->clear_faults = true;
        } else if (strcmp(token, "ARM") == 0) {
            command->arm = true;
        } else if (strncmp(token, "ARM=", 4u) == 0) {
            if (strcmp(token + 4u, "1") != 0) {
                return BB8_ERR_RANGE;
            }
            command->arm = true;
        } else {
            return BB8_ERR_FORMAT;
        }
    }

    if (!any_action) {
        return BB8_ERR_FORMAT;
    }
    if (strcmp(verb, "DRIVE") == 0 && !command->has_drive) {
        return BB8_ERR_FORMAT;
    }
    if (strcmp(verb, "MODE") == 0 && !command->has_mode) {
        return BB8_ERR_FORMAT;
    }
    if (strcmp(verb, "SETPID") == 0) {
        if (pid_mask != 0x3Fu) {
            return BB8_ERR_FORMAT;
        }
        command->pid_set = true;
    }
    if (strcmp(verb, "AUTO") == 0 && !command->has_auto) {
        return BB8_ERR_FORMAT;
    }
    if (strcmp(verb, "CLEAR") == 0 && !command->clear_faults) {
        command->clear_faults = true;
        command->clear_fault_mask = BB8_FAULT_ALL;
    }
    if (strcmp(verb, "CAL") == 0 && !command->has_calibration) {
        return BB8_ERR_FORMAT;
    }
    if (strcmp(verb, "STOP") == 0) {
        command->has_drive = true;
        command->throttle = 0;
        command->turn = 0;
    }

    return BB8_OK;
}

static bb8_status_t parse_legacy_command(const char* body, bb8_command_t* command)
{
    char buffer[BB8_FRAME_MAX + 1];
    char* tokens[BB8_MAX_TOKENS];
    char* cursor;
    char* token;
    size_t count = 0u;
    size_t len;
    char direction;
    char turn;
    char pid_action;
    char auto_action;
    int8_t throttle = 0;
    int8_t turn_value = 0;

    len = strlen(body);
    if (len == 0u || len > BB8_FRAME_MAX) {
        return BB8_ERR_FORMAT;
    }
    memcpy(buffer, body, len + 1u);

    cursor = buffer;
    while ((token = next_token(&cursor)) != NULL && count < BB8_MAX_TOKENS) {
        tokens[count++] = token;
    }
    if (count < 7u) {
        return BB8_ERR_FORMAT;
    }

    direction = tokens[0][0];
    turn = tokens[1][0];
    pid_action = tokens[2][0];
    auto_action = tokens[3][0];

    if (tokens[0][1] != '\0' || tokens[1][1] != '\0' || tokens[2][1] != '\0' ||
        tokens[3][1] != '\0' || tokens[4][1] != '\0' || tokens[5][1] != '\0' ||
        tokens[6][1] != '\0') {
        return BB8_ERR_FORMAT;
    }
    if (direction < '0' || direction > '4') {
        return BB8_ERR_RANGE;
    }
    if (turn < '0' || turn > '2') {
        return BB8_ERR_RANGE;
    }
    if (pid_action < '0' || pid_action > '2') {
        return BB8_ERR_RANGE;
    }
    if (auto_action < '0' || auto_action > '2') {
        return BB8_ERR_RANGE;
    }
    if ((tokens[4][0] != '0' && tokens[4][0] != '1') ||
        (tokens[5][0] != '0' && tokens[5][0] != '1') ||
        (tokens[6][0] != '0' && tokens[6][0] != '1')) {
        return BB8_ERR_RANGE;
    }

    switch (direction) {
    case '1':
        throttle = 60;
        break;
    case '2':
        throttle = -60;
        break;
    case '3':
        turn_value = -60;
        break;
    case '4':
        turn_value = 60;
        break;
    default:
        throttle = 0;
        break;
    }

    if (turn == '1') {
        turn_value = -60;
    } else if (turn == '2') {
        turn_value = 60;
    }

    command->has_drive = true;
    command->throttle = throttle;
    command->turn = turn_value;

    if (pid_action == '1') {
        command->pid_get = true;
    } else if (pid_action == '2') {
        command->pid_reset = true;
    }

    if (auto_action == '1') {
        command->has_auto = true;
        command->auto_report = true;
    } else if (auto_action == '2') {
        command->has_auto = true;
        command->auto_report = false;
    }

    if (tokens[4][0] == '1' || tokens[5][0] == '1' || tokens[6][0] == '1') {
        command->legacy_pid_ignored = true;
    }

    return BB8_OK;
}

bb8_status_t bb8_protocol_decode(const bb8_frame_t* frame, bb8_command_t* command)
{
    char body[BB8_FRAME_MAX + 1];
    size_t len;
    size_t body_len;
    const char* star;
    bb8_status_t status;

    if (frame == NULL || command == NULL) {
        return BB8_ERR_ARG;
    }
    memset(command, 0, sizeof(*command));

    len = strlen(frame->data);
    if (len < 3u || len != (size_t)frame->len) {
        return BB8_ERR_FORMAT;
    }
    if (frame->data[0] != '$' || frame->data[len - 1u] != '#') {
        return BB8_ERR_FORMAT;
    }
    if (len > BB8_FRAME_MAX) {
        return BB8_ERR_OVERFLOW;
    }

    body_len = len - 2u;
    star = strchr(frame->data, '*');
    if (star != NULL) {
        char hex[3];
        char* end = NULL;
        unsigned long expected;
        unsigned long actual;
        size_t offset;

        offset = (size_t)(star - frame->data);
        if (offset + 4u != len) {
            return BB8_ERR_FORMAT;
        }
        hex[0] = frame->data[offset + 1u];
        hex[1] = frame->data[offset + 2u];
        hex[2] = '\0';
        expected = strtoul(hex, &end, 16);
        if (end == hex || *end != '\0' || expected > 0xFFu) {
            return BB8_ERR_FORMAT;
        }
        actual = (unsigned long)bb8_crc8((const uint8_t*)frame->data + 1u, offset - 1u);
        if (actual != expected) {
            return BB8_ERR_CHECKSUM;
        }
        body_len = offset - 1u;
    }

    if (body_len == 0u || body_len > BB8_FRAME_MAX) {
        return BB8_ERR_FORMAT;
    }
    memcpy(body, frame->data + 1u, body_len);
    body[body_len] = '\0';

    if (strncmp(body, "CMD,", 4u) == 0) {
        status = parse_new_command(body, command);
    } else {
        status = parse_legacy_command(body, command);
    }

    if (status != BB8_OK) {
        memset(command, 0, sizeof(*command));
    }
    return status;
}

static bb8_status_t build_frame(const char* body, bool with_crc, bb8_frame_t* frame)
{
    size_t body_len;
    size_t total_len;
    uint8_t crc;
    int written;

    if (body == NULL || frame == NULL) {
        return BB8_ERR_ARG;
    }
    body_len = strlen(body);
    if (body_len == 0u || body_len > BB8_FRAME_MAX) {
        return BB8_ERR_OVERFLOW;
    }
    total_len = 1u + body_len + (with_crc ? 3u : 0u) + 1u;
    if (total_len > BB8_FRAME_MAX) {
        return BB8_ERR_OVERFLOW;
    }

    frame->data[0] = '$';
    memcpy(frame->data + 1u, body, body_len);
    frame->len = (uint8_t)(1u + body_len);

    if (with_crc) {
        crc = bb8_crc8((const uint8_t*)frame->data + 1u, body_len);
        written = snprintf(frame->data + frame->len, BB8_FRAME_MAX - frame->len + 1u,
                           "*%02X", (unsigned int)crc);
        if (written != 3) {
            frame->len = 0u;
            frame->data[0] = '\0';
            return BB8_ERR_OVERFLOW;
        }
        frame->len = (uint8_t)(frame->len + 3u);
    }

    frame->data[frame->len++] = '#';
    frame->data[frame->len] = '\0';
    return BB8_OK;
}

bb8_status_t bb8_protocol_build_drive(int throttle, int turn, bool with_crc, bb8_frame_t* frame)
{
    char body[64];
    int written;

    if (throttle < -100 || throttle > 100 || turn < -100 || turn > 100) {
        return BB8_ERR_RANGE;
    }
    written = snprintf(body, sizeof(body), "CMD,DRIVE,THR=%d,TURN=%d", throttle, turn);
    if (written <= 0 || (size_t)written >= sizeof(body)) {
        return BB8_ERR_FORMAT;
    }
    return build_frame(body, with_crc, frame);
}

bb8_status_t bb8_protocol_build_stop(bool with_crc, bb8_frame_t* frame)
{
    return build_frame("CMD,STOP", with_crc, frame);
}

bb8_status_t bb8_protocol_build_mode(uint8_t mode, bool with_crc, bb8_frame_t* frame)
{
    char body[32];
    int written;

    if (!bb8_mode_valid(mode)) {
        return BB8_ERR_RANGE;
    }
    written = snprintf(body, sizeof(body), "CMD,MODE,%u", (unsigned int)mode);
    if (written <= 0 || (size_t)written >= sizeof(body)) {
        return BB8_ERR_FORMAT;
    }
    return build_frame(body, with_crc, frame);
}

bb8_status_t bb8_protocol_build_auto(bool enabled, bool with_crc, bb8_frame_t* frame)
{
    char body[32];
    int written;

    written = snprintf(body, sizeof(body), "CMD,AUTO,%d", enabled ? 1 : 0);
    if (written <= 0 || (size_t)written >= sizeof(body)) {
        return BB8_ERR_FORMAT;
    }
    return build_frame(body, with_crc, frame);
}

bb8_status_t bb8_protocol_build_clear(uint32_t fault_mask, bool with_crc, bb8_frame_t* frame)
{
    char body[48];
    const char* name = NULL;
    int written;

    if (fault_mask == 0xFFFFFFFFu || fault_mask == 0u) {
        return build_frame("CMD,CLEAR", with_crc, frame);
    }
    if ((fault_mask & 0x00000001u) != 0u) {
        name = "TILT";
    } else if ((fault_mask & 0x00000002u) != 0u) {
        name = "BATTERY";
    } else if ((fault_mask & 0x00000004u) != 0u) {
        name = "COMM";
    } else if ((fault_mask & 0x00000008u) != 0u) {
        name = "SENSOR";
    } else if ((fault_mask & 0x00000010u) != 0u) {
        name = "OVERSPEED";
    } else {
        return BB8_ERR_ARG;
    }

    written = snprintf(body, sizeof(body), "CMD,CLEAR=%s", name);
    if (written <= 0 || (size_t)written >= sizeof(body)) {
        return BB8_ERR_FORMAT;
    }
    return build_frame(body, with_crc, frame);
}

bb8_status_t bb8_protocol_build_arm(bool with_crc, bb8_frame_t* frame)
{
    return build_frame("CMD,ARM", with_crc, frame);
}

bb8_status_t bb8_protocol_build_get_pid(bool with_crc, bb8_frame_t* frame)
{
    return build_frame("CMD,GETPID", with_crc, frame);
}

bb8_status_t bb8_protocol_build_reset_pid(bool with_crc, bb8_frame_t* frame)
{
    return build_frame("CMD,RESETPID", with_crc, frame);
}

bb8_status_t bb8_protocol_build_set_pid(float ap, float ad, float vp, float vi,
                                        float tp, float td, bool with_crc, bb8_frame_t* frame)
{
    char body[128];
    int written;

    if (!bb8_isfinitef(ap) || !bb8_isfinitef(ad) || !bb8_isfinitef(vp) ||
        !bb8_isfinitef(vi) || !bb8_isfinitef(tp) || !bb8_isfinitef(td)) {
        return BB8_ERR_ARG;
    }
    written = snprintf(body, sizeof(body),
                       "CMD,SETPID,AP=%.3f,AD=%.3f,VP=%.3f,VI=%.3f,TP=%.3f,TD=%.3f",
                       (double)ap, (double)ad, (double)vp, (double)vi,
                       (double)tp, (double)td);
    if (written <= 0 || (size_t)written >= sizeof(body)) {
        return BB8_ERR_FORMAT;
    }
    return build_frame(body, with_crc, frame);
}

static float sanitize_float(float value)
{
    return bb8_isfinitef(value) ? value : 0.0f;
}

bb8_status_t bb8_protocol_encode_legacy(const bb8_telemetry_t* telemetry,
                                        char* out, size_t capacity)
{
    int written;

    if (telemetry == NULL || out == NULL || capacity == 0u) {
        return BB8_ERR_ARG;
    }
    written = snprintf(out, capacity,
                       "$LV%.2f,RV%.2f,AC%.2f,GY%.2f,CSB%.2f,VT%.2f#",
                       (double)sanitize_float(telemetry->speed_left_mps),
                       (double)sanitize_float(telemetry->speed_right_mps),
                       (double)sanitize_float(telemetry->acceleration_g),
                       (double)sanitize_float(telemetry->gyro_dps),
                       (double)(sanitize_float(telemetry->distance_mm) / 10.0f),
                       (double)sanitize_float(telemetry->battery_v));
    if (written <= 0 || (size_t)written >= capacity) {
        return BB8_ERR_OVERFLOW;
    }
    return BB8_OK;
}

bb8_status_t bb8_protocol_encode_telemetry(const bb8_telemetry_t* telemetry, bool with_crc,
                                           char* out, size_t capacity)
{
    char body[128];
    uint8_t crc;
    int written;
    int body_written;

    if (telemetry == NULL || out == NULL || capacity == 0u) {
        return BB8_ERR_ARG;
    }

    body_written = snprintf(body, sizeof(body),
                            "T,ANG=%.2f,GY=%.2f,SL=%.2f,SR=%.2f,BAT=%.2f,DST=%.1f,ACC=%.2f,FAULT=%lu,MODE=%u,ARM=%u",
                            (double)sanitize_float(telemetry->pitch_deg),
                            (double)sanitize_float(telemetry->gyro_dps),
                            (double)sanitize_float(telemetry->speed_left_mps),
                            (double)sanitize_float(telemetry->speed_right_mps),
                            (double)sanitize_float(telemetry->battery_v),
                            (double)sanitize_float(telemetry->distance_mm),
                            (double)sanitize_float(telemetry->acceleration_g),
                            (unsigned long)telemetry->faults,
                            (unsigned int)telemetry->mode,
                            telemetry->armed ? 1u : 0u);
    if (body_written <= 0 || (size_t)body_written >= sizeof(body)) {
        return BB8_ERR_OVERFLOW;
    }

    if (with_crc) {
        crc = bb8_crc8((const uint8_t*)body, (size_t)body_written);
        written = snprintf(out, capacity, "$%s*%02X#", body, (unsigned int)crc);
    } else {
        written = snprintf(out, capacity, "$%s#", body);
    }
    if (written <= 0 || (size_t)written >= capacity) {
        return BB8_ERR_OVERFLOW;
    }
    return BB8_OK;
}