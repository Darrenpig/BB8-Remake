#if defined(_MSC_VER)
#define _CRT_SECURE_NO_WARNINGS
#define WIN32_LEAN_AND_MEAN
#define _WIN32_WINNT 0x0600
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#pragma comment(lib, "Ws2_32.lib")
typedef SOCKET bb8_socket_t;
#define BB8_INVALID_SOCKET INVALID_SOCKET
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
typedef int bb8_socket_t;
#define BB8_INVALID_SOCKET (-1)
#endif

#include "bb8_app.h"
#include "bb8_plant.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t now_ms(void)
{
#if defined(_WIN32)
    return (uint32_t)GetTickCount64();
#else
    struct timespec ts;
    (void)clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)((uint64_t)ts.tv_sec * 1000u + (uint64_t)(ts.tv_nsec / 1000000));
#endif
}

static void sleep_ms(unsigned int milliseconds)
{
#if defined(_WIN32)
    Sleep(milliseconds);
#else
    struct timespec ts;
    ts.tv_sec = (time_t)(milliseconds / 1000u);
    ts.tv_nsec = (long)((milliseconds % 1000u) * 1000000u);
    (void)nanosleep(&ts, NULL);
#endif
}

static void close_socket(bb8_socket_t fd)
{
#if defined(_WIN32)
    (void)closesocket(fd);
#else
    (void)close(fd);
#endif
}

static int send_all(bb8_socket_t fd, const char* data, int length)
{
    int sent = 0;
    while (sent < length) {
        int written = (int)send(fd, data + sent, length - sent, 0);
        if (written <= 0) {
            return -1;
        }
        sent += written;
    }
    return 0;
}

static int wait_readable(bb8_socket_t fd, unsigned int timeout_ms)
{
    fd_set read_set;
    struct timeval timeout;
    int result;

    FD_ZERO(&read_set);
    FD_SET(fd, &read_set);
    timeout.tv_sec = (long)(timeout_ms / 1000u);
    timeout.tv_usec = (long)((timeout_ms % 1000u) * 1000u);
#if defined(_WIN32)
    result = select(0, &read_set, NULL, NULL, &timeout);
#else
    result = select((int)(fd + 1), &read_set, NULL, NULL, &timeout);
#endif
    return result;
}

int main(int argc, char** argv)
{
    const char* host = "127.0.0.1";
    int port = 5555;
    bb8_socket_t listen_fd;
    bb8_socket_t client_fd;
    struct sockaddr_in address;
    int reuse = 1;
    int i;
    bb8_app_t app;
    bb8_app_config_t config;
    bb8_plant_t plant;
    bb8_plant_config_t plant_config;
    uint32_t last_step_ms;

#if defined(_WIN32)
    WSADATA wsa_data;
    if (WSAStartup(MAKEWORD(2, 2), &wsa_data) != 0) {
        printf("error: WSAStartup failed\n");
        return 2;
    }
#endif

    for (i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--port") == 0 && i + 1 < argc) {
            port = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--host") == 0 && i + 1 < argc) {
            host = argv[++i];
        } else {
            printf("usage: bb8_server [--host 127.0.0.1] [--port 5555]\n");
#if defined(_WIN32)
            (void)WSACleanup();
#endif
            return 2;
        }
    }

    listen_fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (listen_fd == BB8_INVALID_SOCKET) {
        printf("error: socket failed\n");
        return 2;
    }
    (void)setsockopt(listen_fd, SOL_SOCKET, SO_REUSEADDR, (const char*)&reuse, (int)sizeof(reuse));

    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_port = htons((unsigned short)port);
    if (inet_pton(AF_INET, host, &address.sin_addr) != 1) {
        printf("error: invalid host %s\n", host);
        close_socket(listen_fd);
        return 2;
    }
    if (bind(listen_fd, (struct sockaddr*)&address, (int)sizeof(address)) != 0) {
        printf("error: bind %s:%d failed\n", host, port);
        close_socket(listen_fd);
        return 2;
    }
    if (listen(listen_fd, 1) != 0) {
        printf("error: listen failed\n");
        close_socket(listen_fd);
        return 2;
    }

    printf("bb8_server listening on %s:%d\n", host, port);
    fflush(stdout);
    client_fd = accept(listen_fd, NULL, NULL);
    if (client_fd == BB8_INVALID_SOCKET) {
        printf("error: accept failed\n");
        close_socket(listen_fd);
        return 2;
    }
    printf("bb8_server client connected\n");
    fflush(stdout);

    bb8_app_defaults(&config);
    config.telemetry_period_ms = 100u;
    config.telemetry_crc = true;
    bb8_app_init(&app, &config);
    bb8_plant_defaults(&plant_config);
    bb8_plant_init(&plant, &plant_config);

    last_step_ms = now_ms();
    for (;;) {
        int ready = wait_readable(client_fd, 5u);
        if (ready > 0) {
            char buffer[256];
            int received = (int)recv(client_fd, buffer, (int)sizeof(buffer), 0);
            int index;
            uint32_t received_ms;
            if (received <= 0) {
                break;
            }
            received_ms = now_ms();
            for (index = 0; index < received; ++index) {
                (void)bb8_app_rx_byte(&app, (uint8_t)buffer[index], received_ms);
            }
        } else if (ready < 0) {
            break;
        }

        {
            uint32_t current_ms = now_ms();
            uint32_t elapsed_ms = current_ms - last_step_ms;
            if (elapsed_ms >= 5u) {
                float dt = (float)elapsed_ms / 1000.0f;
                bb8_sensors_t sensors;
                bb8_app_output_t output;

                if (dt > 0.05f) {
                    dt = 0.05f;
                }
                last_step_ms = current_ms;
                memset(&sensors, 0, sizeof(sensors));
                sensors.pitch_deg = plant.pitch_rad * BB8_RAD_TO_DEG;
                sensors.gyro_dps = plant.pitch_rate_rad_s * BB8_RAD_TO_DEG;
                sensors.speed_left_mps = plant.speed_mps;
                sensors.speed_right_mps = plant.speed_mps;
                sensors.battery_v = plant.battery_v;
                sensors.distance_mm = 500.0f;
                sensors.sensor_ok = true;

                output = bb8_app_step(&app, &sensors, current_ms, dt);
                if (output.tx_ready) {
                    (void)send_all(client_fd, output.tx, (int)strlen(output.tx));
                }
                bb8_plant_step(&plant, &output.motors, dt);
            } else {
                sleep_ms(1u);
            }
        }
    }

    printf("bb8_server disconnected\n");
    fflush(stdout);
    close_socket(client_fd);
    close_socket(listen_fd);
#if defined(_WIN32)
    (void)WSACleanup();
#endif
    return 0;
}