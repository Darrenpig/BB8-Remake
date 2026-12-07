#include "bb8_mode.h"

#include <stddef.h>

static const char* const mode_names[BB8_MODE_COUNT] = {
    "NORMAL",
    "ULTRASONIC_FOLLOW",
    "ULTRASONIC_AVOID",
    "WEIGHT",
    "PS2",
    "LINE_TRACK",
    "DIFF_LINE_TRACK",
    "K210_QR",
    "K210_LINE",
    "K210_FOLLOW",
    "K210_SELF_LEARN",
    "K210_MNIST",
    "LIDAR_AVOID",
    "LIDAR_FOLLOW",
    "LIDAR_ALARM",
    "LIDAR_PATROL",
    "LIDAR_LINE",
    "LIDAR_WALL",
    "CCD_LINE",
    "ELECTROMAGNETIC_LINE"
};

const char* bb8_mode_name(uint8_t mode)
{
    if (!bb8_mode_valid(mode)) {
        return "INVALID";
    }
    return mode_names[mode];
}

bool bb8_mode_valid(uint8_t mode)
{
    return mode < (uint8_t)BB8_MODE_COUNT;
}

void bb8_mode_manager_init(bb8_mode_manager_t* manager, uint8_t initial_mode)
{
    if (manager == NULL) {
        return;
    }
    manager->current = bb8_mode_valid(initial_mode) ? initial_mode : (uint8_t)BB8_MODE_NORMAL;
    manager->previous = manager->current;
    manager->change_count = 0u;
}

bb8_status_t bb8_mode_manager_set(bb8_mode_manager_t* manager, uint8_t mode)
{
    if (manager == NULL) {
        return BB8_ERR_ARG;
    }
    if (!bb8_mode_valid(mode)) {
        return BB8_ERR_RANGE;
    }
    if (manager->current != mode) {
        manager->previous = manager->current;
        manager->current = mode;
        manager->change_count++;
    }
    return BB8_OK;
}

bb8_status_t bb8_mode_manager_next(bb8_mode_manager_t* manager)
{
    uint8_t next;

    if (manager == NULL) {
        return BB8_ERR_ARG;
    }
    next = (uint8_t)((manager->current + 1u) % (uint8_t)BB8_MODE_COUNT);
    return bb8_mode_manager_set(manager, next);
}

bb8_status_t bb8_mode_manager_previous(bb8_mode_manager_t* manager)
{
    uint8_t previous;

    if (manager == NULL) {
        return BB8_ERR_ARG;
    }
    if (manager->current == 0u) {
        previous = (uint8_t)(BB8_MODE_COUNT - 1);
    } else {
        previous = (uint8_t)(manager->current - 1u);
    }
    return bb8_mode_manager_set(manager, previous);
}