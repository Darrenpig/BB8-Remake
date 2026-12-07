#ifndef BB8_MODE_H
#define BB8_MODE_H

#include "bb8_types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    BB8_MODE_NORMAL = 0,
    BB8_MODE_ULTRASONIC_FOLLOW,
    BB8_MODE_ULTRASONIC_AVOID,
    BB8_MODE_WEIGHT,
    BB8_MODE_PS2,
    BB8_MODE_LINE_TRACK,
    BB8_MODE_DIFF_LINE_TRACK,
    BB8_MODE_K210_QR,
    BB8_MODE_K210_LINE,
    BB8_MODE_K210_FOLLOW,
    BB8_MODE_K210_SELF_LEARN,
    BB8_MODE_K210_MNIST,
    BB8_MODE_LIDAR_AVOID,
    BB8_MODE_LIDAR_FOLLOW,
    BB8_MODE_LIDAR_ALARM,
    BB8_MODE_LIDAR_PATROL,
    BB8_MODE_LIDAR_LINE,
    BB8_MODE_LIDAR_WALL,
    BB8_MODE_CCD_LINE,
    BB8_MODE_ELECTROMAGNETIC_LINE,
    BB8_MODE_COUNT
} bb8_mode_t;

typedef struct {
    uint8_t current;
    uint8_t previous;
    uint32_t change_count;
} bb8_mode_manager_t;

const char* bb8_mode_name(uint8_t mode);
bool bb8_mode_valid(uint8_t mode);
void bb8_mode_manager_init(bb8_mode_manager_t* manager, uint8_t initial_mode);
bb8_status_t bb8_mode_manager_set(bb8_mode_manager_t* manager, uint8_t mode);
bb8_status_t bb8_mode_manager_next(bb8_mode_manager_t* manager);
bb8_status_t bb8_mode_manager_previous(bb8_mode_manager_t* manager);

#ifdef __cplusplus
}
#endif

#endif