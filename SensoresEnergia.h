#ifndef SENSORES_ENERGIA_H
#define SENSORES_ENERGIA_H

#include "Config.h"
#include "Logger.h"
#include <math.h>

// ═══════════════════════════════════════════════════════════════════
//  CÁLCULO E FILTRAGEM TRUE RMS DE CORRENTE E POTÊNCIA (W)
//  Com Supressão de Ruído por Soma dos Quadrados e Fator de Potência
// ═══════════════════════════════════════════════════════════════════

inline float calcularCorrente(uint8_t pino) {
    if (pino == 255 || pino == 0) return 0.0f;
    const float ACS_SENSITIVITY = 0.185f; // Sensibilidade para ACS712-5A (185mV/A)

    unsigned long inicioAmostragem = millis();
    long somaADC = 0;
    int numAmostras = 0;

    // Buffer para 1 ciclo completo da rede de 60Hz (~16.7ms) - Ultrarrápido e Preciso!
    int amostrasBuffer[180];
    while (millis() - inicioAmostragem < 18 && numAmostras < 180) {
        int leitura = analogRead(pino);
        amostrasBuffer[numAmostras] = leitura;
        somaADC += leitura;
        numAmostras++;
        delayMicroseconds(80);
    }

    if (numAmostras < 10) return 0.0f;

    // 1. Calcula o centro DC real (Vref / Offset do sensor ACS712)
    float vCentroADC = (float)somaADC / (float)numAmostras;

    // 2. Integração True RMS (Soma dos Quadrados das Diferenças em relação ao centro)
    // Isso cancela estatisticamente ruídos aleatórios do ADC do ESP32
    double somaQuadradosDiff = 0.0;
    for (int i = 0; i < numAmostras; i++) {
        float diff = (float)amostrasBuffer[i] - vCentroADC;
        somaQuadradosDiff += (double)(diff * diff);
    }

    float rmsADC = sqrt(somaQuadradosDiff / (double)numAmostras);

    // Converte a variação RMS do ADC para Volts RMS no pino
    float vRms = (rmsADC * 3.3f) / 4095.0f;

    // Converte Volts RMS para Corrente RMS (Amperes)
    float correnteRMS = vRms / ACS_SENSITIVITY;

    // Filtro de Ruído Residual (Banda Morta): descarta variações < 35mA (~4.4W em 127V)
    if (correnteRMS < 0.035f) {
        return 0.0f;
    }

    return correnteRMS;
}

inline void processarMedicaoEnergia() {
    float correntes[6] = {0};
    float potencias[6] = {0};
    float potTotal     = 0.0f;
    double kwhDelta[6] = {0};

    // Lê os estados físicos dos relés para zerar imediatamente canais desligados
    bool statusReles[6] = {false};
    if (xSemaphoreTake(xMutexReles, pdMS_TO_TICKS(15)) == pdTRUE) {
        for (int i = 0; i < 6; i++) {
            statusReles[i] = g_reles.status[i];
        }
        xSemaphoreGive(xMutexReles);
    }
    
    float tensaoLocal = 127.0f;
    if (xSemaphoreTake(xMutexConfig, pdMS_TO_TICKS(15)) == pdTRUE) {
        tensaoLocal = g_config.tensaoRede;
        xSemaphoreGive(xMutexConfig);
    }

    static unsigned long ultimaMedicao = 0;
    unsigned long agora = millis();
    double deltaHoras = (ultimaMedicao == 0)
        ? (double)INTERVALO_CORRENTE / 3600000.0
        : (double)(agora - ultimaMedicao) / 3600000.0;
    ultimaMedicao = agora;

    for (int i = 0; i < 6; i++) {
        // SE A TOMADA ESTIVER DESLIGADA (RELÉ ABERTO), FORÇA 0.0A E 0.0W
        // Isso elimina 100% de oscilações fantasmas quando a tomada está desligada
        if (!statusReles[i]) {
            correntes[i] = 0.0f;
            potencias[i] = 0.0f;
            kwhDelta[i]  = 0.0;
            continue;
        }

        correntes[i] = calcularCorrente(ACS_PINOS[i]);
        vTaskDelay(pdMS_TO_TICKS(1)); // Yield rápido de CPU

        // Cargas pequenas e indutivas de aquário (bombas/filtros ~10W a 30W) possuem Fator de Potência ~0.68 - 0.72.
        // Aquecedores e resistências (cargas puramente resistivas) possuem FP ~0.98.
        // Ajuste dinâmico de FP para potência ativa real P (Watts) = V * I * FP:
        float fatorPotencia = (correntes[i] < 0.25f) ? 0.70f : 0.95f;

        potencias[i] = correntes[i] * tensaoLocal * fatorPotencia;

        potTotal    += potencias[i];
        kwhDelta[i]  = (double)(potencias[i] * deltaHoras) / 1000.0;
    }

    if (xSemaphoreTake(xMutexDados, pdMS_TO_TICKS(15)) == pdTRUE) {
        double kwhTotalAcc = 0.0;
        for (int i = 0; i < 6; i++) {
            g_dados.corrente[i]  = correntes[i];
            g_dados.potenciaW[i] = potencias[i];
            g_dados.kwh[i]      += kwhDelta[i];
            kwhTotalAcc         += g_dados.kwh[i];
        }
        g_dados.potenciaTotalW = potTotal;
        g_dados.kwhTotal       = kwhTotalAcc;
        xSemaphoreGive(xMutexDados);
    }
}

#endif // SENSORES_ENERGIA_H
