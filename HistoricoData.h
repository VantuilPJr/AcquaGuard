#ifndef HISTORICO_DATA_H
#define HISTORICO_DATA_H

#include "Config.h"
#include "Logger.h"
#include <SPIFFS.h>
#include <time.h>
#include <ArduinoJson.h>

// ═══════════════════════════════════════════════════════════════════
//  1. ESTRUTURA E ARMAZENAMENTO DE HISTÓRICO (RAM + SPIFFS)
// ═══════════════════════════════════════════════════════════════════
//
//  PROTEÇÃO DE FLASH (WEAR LEVELING):
//  - Amostragem em RAM (SRAM): A cada 15 minutos (96 pontos / 24h). Zero gravações na Flash.
//  - Amostragem em SPIFFS: Apenas 1 gravação por hora (24 gravações / dia).
//    Vida útil estimada da memória Flash: > 100 ANOS (limite 100.000 ciclos).
// ═══════════════════════════════════════════════════════════════════

struct PontoRam {
    uint32_t timestamp; // Unix epoch ou millis
    float    temp;
    float    ph;
    float    kwh;
    bool     phValido;
};

#define TAM_BUFFER_RAM 96 // 24 Horas x 4 amostras por hora = 96 pontos

static PontoRam g_ringBufferRam[TAM_BUFFER_RAM];
static int      g_ringIndexHead = 0;
static int      g_ringCount     = 0;

static unsigned long g_tUltimaAmostraRam  = 0;
static unsigned long g_tUltimaAmostraFlash = 0;

// Acumuladores de média para a gravação horária
static float g_somaTempHora = 0.0f;
static float g_somaPhHora   = 0.0f;
static int   g_qtdTemperaturasHora = 0;
static int   g_qtdPhHora = 0;

inline void initHistorico() {
    g_tUltimaAmostraRam   = millis();
    g_tUltimaAmostraFlash = millis();
    addLog("[Histórico] Módulo de Histórico com Proteção de Flash inicializado!");
}

// Adiciona um ponto no buffer circular de RAM (SRAM)
inline void adicionarPontoRam(uint32_t ts, float temp, float ph, bool phValido, float kwh) {
    if (xSemaphoreTake(xMutexDados, pdMS_TO_TICKS(50)) == pdTRUE) {
        g_ringBufferRam[g_ringIndexHead].timestamp = ts;
        g_ringBufferRam[g_ringIndexHead].temp      = temp;
        g_ringBufferRam[g_ringIndexHead].ph        = ph;
        g_ringBufferRam[g_ringIndexHead].kwh       = kwh;
        g_ringBufferRam[g_ringIndexHead].phValido  = phValido;

        g_ringIndexHead = (g_ringIndexHead + 1) % TAM_BUFFER_RAM;
        if (g_ringCount < TAM_BUFFER_RAM) g_ringCount++;
        xSemaphoreGive(xMutexDados);
    }
}

// Grava 1 registro consolidado na Flash (SPIFFS) uma vez por hora (24 escritas/dia)
inline void gravarPontoFlash(uint32_t ts, float tempMedia, float phMedia, float kwhTotal) {
    if (xSemaphoreTake(xMutexFs, pdMS_TO_TICKS(250)) != pdTRUE) {
        addLog("[Histórico Flash] Sistema de arquivos ocupado; ponto será tentado no próximo ciclo.");
        return;
    }
    // Checagem de tamanho do arquivo (evita crescimento ilimitado no SPIFFS)
    if (SPIFFS.exists("/historico.csv")) {
        File checkFile = SPIFFS.open("/historico.csv", FILE_READ);
        if (checkFile && checkFile.size() > 300000) { // Se passar de ~300KB (~8760 linhas/1 ano)
            checkFile.close();
            SPIFFS.remove("/historico_anterior.csv");
            if (SPIFFS.rename("/historico.csv", "/historico_anterior.csv")) {
                addLog("[Histórico Flash] Arquivo rotacionado; a geração anterior foi preservada.");
            }
        } else if (checkFile) {
            checkFile.close();
        }
    }

    File file = SPIFFS.open("/historico.csv", FILE_APPEND);
    if (file) {
        file.printf("%lu,%.1f,%.2f,%.3f\n", (unsigned long)ts, tempMedia, phMedia, kwhTotal);
        file.close();
        addLogf("[Histórico Flash] Gravado log horário -> Temp: %.1f°C | pH: %.2f | kWh: %.3f\n", tempMedia, phMedia, kwhTotal);
    } else {
        addLog("[Histórico Flash] Erro ao abrir /historico.csv para gravação.");
    }
    xSemaphoreGive(xMutexFs);
}

inline void processarHistorico() {
    unsigned long agora = millis();

    // 1. Amostragem em RAM a cada 15 minutos (900.000 ms)
    if (agora - g_tUltimaAmostraRam >= 900000UL || g_ringCount == 0) {
        g_tUltimaAmostraRam = agora;

        DadosSensores d;
        if (xSemaphoreTake(xMutexDados, pdMS_TO_TICKS(30)) != pdTRUE) return;
        d = g_dados;
        xSemaphoreGive(xMutexDados);

        uint32_t tsEpoch = (uint32_t)time(NULL);
        if (tsEpoch < 1600000000UL) tsEpoch = (uint32_t)(agora / 1000UL); // Fallback se sem NTP

        // Temperatura e pH são independentes: uma sonda de pH ausente não
        // pode impedir o gráfico de temperatura e consumo de registrar dados.
        if (d.ds18b20Ok && numeroFinito(d.temperatura)) {
            const bool phValido = d.phValido && numeroFinito(d.ph);
            adicionarPontoRam(tsEpoch, d.temperatura, phValido ? d.ph : 0.0f,
                              phValido, (float)d.kwhTotal);
            g_somaTempHora    += d.temperatura;
            g_qtdTemperaturasHora++;
            if (phValido) {
                g_somaPhHora += d.ph;
                g_qtdPhHora++;
            }
        }
    }

    // 2. Gravação Horária na Flash (SPIFFS) a cada 1 hora (3.600.000 ms)
    if (agora - g_tUltimaAmostraFlash >= 3600000UL) {
        g_tUltimaAmostraFlash = agora;

        if (g_qtdTemperaturasHora > 0) {
            float tempMedia = g_somaTempHora / g_qtdTemperaturasHora;
            float phMedia   = g_qtdPhHora > 0 ? g_somaPhHora / g_qtdPhHora : NAN;

            double kwhTot = 0.0;
            if (xSemaphoreTake(xMutexDados, pdMS_TO_TICKS(30)) == pdTRUE) {
                kwhTot = g_dados.kwhTotal;
                xSemaphoreGive(xMutexDados);
            }

            uint32_t tsEpoch = (uint32_t)time(NULL);
            if (tsEpoch < 1600000000UL) tsEpoch = (uint32_t)(agora / 1000UL);

            gravarPontoFlash(tsEpoch, tempMedia, phMedia, (float)kwhTot);

            // Reseta acumuladores para a próxima hora
            g_somaTempHora    = 0.0f;
            g_somaPhHora      = 0.0f;
            g_qtdTemperaturasHora = 0;
            g_qtdPhHora = 0;
        }
    }
}

// Gera resposta JSON para o gráfico dependendo do intervalo selecionado (24h, 7d, 30d, 1y)
inline String gerarJsonHistorico(const String& range) {
    DynamicJsonDocument doc(6144);
    JsonArray labels = doc.createNestedArray("labels");
    JsonArray temp   = doc.createNestedArray("temperatura");
    JsonArray ph     = doc.createNestedArray("ph");
    JsonArray kwh    = doc.createNestedArray("kwh");

    if (range == "24h" || range.length() == 0) {
        // Retorna amostras de RAM (96 pontos das últimas 24h)
        if (xSemaphoreTake(xMutexDados, pdMS_TO_TICKS(50)) == pdTRUE) {
            int startIdx = (g_ringCount < TAM_BUFFER_RAM) ? 0 : g_ringIndexHead;
            for (int i = 0; i < g_ringCount; i++) {
                int idx = (startIdx + i) % TAM_BUFFER_RAM;
                uint32_t ts = g_ringBufferRam[idx].timestamp;

                char timeStr[16];
                if (ts > 1600000000UL) {
                    time_t t = (time_t)ts;
                    struct tm* tmInfo = localtime(&t);
                    strftime(timeStr, sizeof(timeStr), "%H:%M", tmInfo);
                } else {
                    snprintf(timeStr, sizeof(timeStr), "-%d min", (g_ringCount - i) * 15);
                }

                labels.add(timeStr);
                temp.add(roundf(g_ringBufferRam[idx].temp * 10.0f) / 10.0f);
                if (g_ringBufferRam[idx].phValido) ph.add(roundf(g_ringBufferRam[idx].ph * 100.0f) / 100.0f);
                else ph.add(nullptr);
                kwh.add(roundf(g_ringBufferRam[idx].kwh * 1000.0f) / 1000.0f);
            }
            xSemaphoreGive(xMutexDados);
        }
    } else {
        // Lé do arquivo /historico.csv no SPIFFS
        if (xSemaphoreTake(xMutexFs, pdMS_TO_TICKS(250)) != pdTRUE) {
            String jsonOut;
            serializeJson(doc, jsonOut);
            return jsonOut;
        }
        File file = SPIFFS.open("/historico.csv", FILE_READ);
        if (file) {
            int stepFilter  = (range == "7d") ? 1 : ((range == "30d") ? 6 : 24); // Agrupa pontos para não sobrecarregar
            int stepCounter = 0;
            const int maxPontosResposta = 96;

            while (file.available() && labels.size() < maxPontosResposta) {
                String line = file.readStringUntil('\n');
                line.trim();
                if (line.length() < 5) continue;

                stepCounter++;
                if (stepCounter % stepFilter != 0) continue;

                int c1 = line.indexOf(',');
                int c2 = line.indexOf(',', c1 + 1);
                int c3 = line.indexOf(',', c2 + 1);

                if (c1 > 0 && c2 > c1 && c3 > c2) {
                    uint32_t ts = (uint32_t)line.substring(0, c1).toInt();
                    float tVal  = line.substring(c1 + 1, c2).toFloat();
                    String pTexto = line.substring(c2 + 1, c3);
                    bool pValido = !pTexto.equalsIgnoreCase("nan");
                    float pVal  = pValido ? pTexto.toFloat() : 0.0f;
                    float kVal  = line.substring(c3 + 1).toFloat();

                    char dateStr[20];
                    if (ts > 1600000000UL) {
                        time_t t = (time_t)ts;
                        struct tm* tmInfo = localtime(&t);
                        if (range == "7d") strftime(dateStr, sizeof(dateStr), "%a %Hh", tmInfo);
                        else strftime(dateStr, sizeof(dateStr), "%d/%m", tmInfo);
                    } else {
                        snprintf(dateStr, sizeof(dateStr), "Ponto %d", stepCounter);
                    }

                    labels.add(dateStr);
                    temp.add(roundf(tVal * 10.0f) / 10.0f);
                    if (pValido) ph.add(roundf(pVal * 100.0f) / 100.0f);
                    else ph.add(nullptr);
                    kwh.add(roundf(kVal * 1000.0f) / 1000.0f);
                }
            }
            file.close();
        }
        xSemaphoreGive(xMutexFs);
    }

    String jsonOut;
    serializeJson(doc, jsonOut);
    return jsonOut;
}

#endif // HISTORICO_DATA_H
