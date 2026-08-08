#ifndef LOGGER_H
#define LOGGER_H

#include "Config.h"
#include <time.h>
#include <stdarg.h>

#define MAX_LOG_SIZE 2048
extern String g_logBuffer;

inline bool obterHoraAtual(String& hora) {
    struct tm timeinfo;
    if (!getLocalTime(&timeinfo, 10)) {
        hora = "";
        return false;
    }
    char buf[6];
    strftime(buf, sizeof(buf), "%H:%M", &timeinfo);
    hora = String(buf);
    return true;
}

inline String getHoraAtual() {
    String hora;
    return obterHoraAtual(hora) ? hora : "--:--";
}

inline void addLog(String msg) {
    String timeStr = getHoraAtual();
    String linha = "[" + timeStr + "] " + msg + "\n";
    Serial.print(linha);

    if (xMutexLog != NULL && xSemaphoreTake(xMutexLog, pdMS_TO_TICKS(30)) == pdTRUE) {
        g_logBuffer += linha;
        if (g_logBuffer.length() > MAX_LOG_SIZE) {
            int firstNewline = g_logBuffer.indexOf('\n');
            if (firstNewline != -1) g_logBuffer.remove(0, firstNewline + 1);
            else g_logBuffer = "";
        }
        xSemaphoreGive(xMutexLog);
    }
}

inline void addLogf(const char *format, ...) {
    char buf[256];
    va_list args;
    va_start(args, format);
    vsnprintf(buf, sizeof(buf), format, args);
    va_end(args);
    addLog(String(buf));
}

#endif // LOGGER_H
