#include <stdio.h>
#include <string.h>

#include "lwip/sockets.h"
#include "lwip/netdb.h"
#include "lwip/inet.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "i2c.h"
#include "ssd1306.h"
#include "fonts.h"
#include "wifi.h"

#define SERVER_IP   "192.168.4.1"
#define SERVER_PORT 5000

static void tcp_client_task(void *pv)
{
    struct sockaddr_in server_addr;

    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(SERVER_PORT);

    inet_pton(AF_INET,
              SERVER_IP,
              &server_addr.sin_addr);

    while (1)
    {
        int sock =
            socket(AF_INET,
                   SOCK_STREAM,
                   IPPROTO_IP);

        if (sock < 0)
        {
            vTaskDelay(pdMS_TO_TICKS(2000));
            continue;
        }

        if (connect(sock,
                    (struct sockaddr *)&server_addr,
                    sizeof(server_addr)) != 0)
        {
            close(sock);

            ssd1306_fill(Black);
            ssd1306_set_cursor(0,0);
            ssd1306_write_string(
                "Servidor OFF",
                Font_7x10,
                White);

            ssd1306_update_screen();

            vTaskDelay(pdMS_TO_TICKS(2000));
            continue;
        }

        while (1)
        {
            char rx_buffer[128];

            int len =
                recv(sock,
                     rx_buffer,
                     sizeof(rx_buffer)-1,
                     0);

            if (len <= 0)
            {
                break;
            }

            rx_buffer[len] = 0;

            float temp = 0;
            float press = 0;

            sscanf(rx_buffer,
                   "TEMP=%f;PRESS=%f",
                   &temp,
                   &press);

            char linha[32];

            ssd1306_fill(Black);

            sprintf(linha,
                    "Temp: %.1f C",
                    temp);

            ssd1306_set_cursor(0,0);

            ssd1306_write_string(
                linha,
                Font_7x10,
                White);

            sprintf(linha,
                    "Press:");

            ssd1306_set_cursor(0,20);

            ssd1306_write_string(
                linha,
                Font_7x10,
                White);

            sprintf(linha,
                    "%.0f Pa",
                    press);

            ssd1306_set_cursor(0,35);

            ssd1306_write_string(
                linha,
                Font_7x10,
                White);

            ssd1306_update_screen();
        }

        close(sock);

        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

void app_main(void)
{
    i2c_master_init();

    ssd1306_init();

    ssd1306_fill(Black);

    ssd1306_set_cursor(0,0);

    ssd1306_write_string(
        "Conectando...",
        Font_7x10,
        White);

    ssd1306_update_screen();

    wifi_init_sta();

    xTaskCreate(
        tcp_client_task,
        "tcp_client",
        4096,
        NULL,
        5,
        NULL);
}