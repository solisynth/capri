// SPDX-FileCopyrightText: 2026 Solisynth
// SPDX-License-Identifier: GPL-3.0-or-later

#include "uart.h"


void Uart_Print(char *str)
{
    HAL_UART_Transmit(&huart1, (uint8_t*)str, strlen(str), HAL_MAX_DELAY);
}

void Uart_PrintLn(char *str)
{
    Uart_Print(str);
    Uart_Print("\r\n");
}

void Uart_PrintUint16(uint16_t value)
{
    char buffer[50];
    sprintf(buffer, "ADC Value: %d", value);
    Uart_PrintLn(buffer);
}

#ifndef FW_VERSION
#define FW_VERSION "unknown"
#endif

// Boot banner
#define UART_BANNER_WIDTH 41  // inner width of the frame

static const char *const uart_banner_logo[] = {
    "",
    "      ____    _    ____  ____  ___",
    "     / ___|  / \\  |  _ \\|  _ \\|_ _|",
    "    | |     / _ \\ | |_) | |_) || |",
    "    | |___ / ___ \\|  __/|  _ < | |",
    "     \\____/_/   \\_\\_|   |_| \\_\\___|",
    "",
    "     . . . . . . . . . . . . . . . .",
    "",
    "     Entwined Dual Switching Sequencer",
    "",
    "     solisynth",
    "     firmware " FW_VERSION,
    "",
};

static void Uart_PrintBannerLine(const char *text)
{
    char line[UART_BANNER_WIDTH + 16];
    snprintf(line, sizeof(line), "  | %-*.*s |", UART_BANNER_WIDTH, UART_BANNER_WIDTH, text);
    Uart_PrintLn(line);
}

void Uart_PrintBanner(void)
{
    Uart_PrintLn("");
    Uart_PrintLn("  .-------------------------------------------.");
    Uart_PrintLn("  | (o)                                   (o) |");
    for (size_t i = 0; i < sizeof(uart_banner_logo) / sizeof(uart_banner_logo[0]); i++)
        Uart_PrintBannerLine(uart_banner_logo[i]);
    Uart_PrintLn("  | (o)                                   (o) |");
    Uart_PrintLn("  '-------------------------------------------'");
    Uart_PrintLn("");
}
