#ifndef SENSOR_PH_H
#define SENSOR_PH_H

#include "Config.h"
#include "Logger.h"
#include <math.h>

inline void initSensorPH() {
    // No ESP32, NÃO deve ser usado pinMode() em pino analógico, pois desativa o roteamento do ADC!
    analogReadResolution(12);
    analogSetPinAttenuation(PINO_ANALOG_PH, ADC_11db);
}

inline bool calcularPH(float& phCalculado) {
    const int NUM_AMOSTRAS = 15;
    long soma = 0;

    for (int i = 0; i < NUM_AMOSTRAS; i++) {
        soma += analogRead(PINO_ANALOG_PH);
        delayMicroseconds(100); // 100us RÁPIDO em vez de vTaskDelay(10ms)! Executa em 1.5ms em vez de 200ms!
    }
    float mediaADC = (float)soma / (float)NUM_AMOSTRAS;

    // Filtro Suave de Média Móvel Exponencial (EMA) para estabilização de leitura
    static float s_adcFiltrado = -1.0f;
    if (s_adcFiltrado < 0.0f) {
        s_adcFiltrado = mediaADC;
    } else {
        s_adcFiltrado = s_adcFiltrado * 0.75f + mediaADC * 0.25f;
    }
    mediaADC = s_adcFiltrado;

    if (xSemaphoreTake(xMutexDados, pdMS_TO_TICKS(15)) == pdTRUE) {
        g_dados.phUltimoAdc = mediaADC;
        xSemaphoreGive(xMutexDados);
    }

    float adc7 = 2048.0f;
    float adc4 = 1300.0f;
    float adc10 = 2800.0f;

    if (xSemaphoreTake(xMutexConfig, pdMS_TO_TICKS(15)) != pdTRUE) return false;
    adc7 = g_config.phAdc7;
    adc4 = g_config.phAdc4;
    adc10 = g_config.phAdc10;
    xSemaphoreGive(xMutexConfig);

    // Leitura saturada, calibração corrompida ou ausência de sonda não pode
    // ser convertida em um pH aparentemente válido para o controlador de CO2.
    if (mediaADC <= 10.0f || mediaADC >= 4085.0f || !numeroFinito(adc7) ||
        !numeroFinito(adc4) || adc7 < 10.0f || adc7 > 4085.0f ||
        adc4 < 10.0f || adc4 > 4085.0f || fabs(adc4 - adc7) < 30.0f) return false;

    // Calibração por segmentos: usa pH 4/7 em toda a faixa e acrescenta o
    // ponto pH 10 no lado alcalino quando ele é coerente com os demais.
    float ph = 7.0f + (mediaADC - adc7) * (4.0f - 7.0f) / (adc4 - adc7);
    bool ponto10Valido = numeroFinito(adc10) && adc10 > 10.0f && adc10 < 4085.0f &&
                          fabs(adc10 - adc7) >= 30.0f && (adc10 - adc7) * (adc7 - adc4) > 0.0f;
    bool ladoAlcalino = (adc10 > adc7) ? (mediaADC >= adc7) : (mediaADC <= adc7);
    if (ponto10Valido && ladoAlcalino) {
        ph = 7.0f + (mediaADC - adc7) * (10.0f - 7.0f) / (adc10 - adc7);
    }

    if (!numeroFinito(ph) || ph < 0.0f || ph > 14.0f) return false;
    phCalculado = ph;
    return true;
}

inline void processarLeituraPH() {
    float val = 0.0f;
    bool valido = calcularPH(val);
    if (xSemaphoreTake(xMutexDados, pdMS_TO_TICKS(15)) == pdTRUE) {
        g_dados.ph = valido ? val : 0.0f;
        g_dados.phValido = valido;
        xSemaphoreGive(xMutexDados);
    }
}

#endif // SENSOR_PH_H
