#ifndef TOMADAS_H
#define TOMADAS_H

#include "Config.h"
#include "Logger.h"

inline void initTomadas() {
    pinMode(LED_AZUL, OUTPUT);
    pinMode(LED_VERMELHO, OUTPUT);
    pinMode(LED_VERDE, OUTPUT);
    pinMode(LED_AMARELO, OUTPUT);

    digitalWrite(LED_AZUL, HIGH);
    digitalWrite(LED_VERMELHO, LOW);

    for (int i = 0; i < 6; i++) {
        pinMode(RELE_PINOS[i], OUTPUT);
        digitalWrite(RELE_PINOS[i], RELE_DESLIGADO);
    }
}

inline void processarLogicaTomadas() {
    ConfigSistema cfg;
    EstadoReles   estadoRelesAtual;
    DadosSensores dadosAtuais;
    uint32_t versaoConfig;
    uint32_t versaoReles;

    // Nunca execute a automação com valores default se algum snapshot falhar.
    if (xSemaphoreTake(xMutexConfig, pdMS_TO_TICKS(30)) != pdTRUE) return;
    cfg = g_config;
    versaoConfig = g_versaoConfig;
    xSemaphoreGive(xMutexConfig);

    if (xSemaphoreTake(xMutexReles, pdMS_TO_TICKS(30)) != pdTRUE) return;
    estadoRelesAtual = g_reles;
    versaoReles = g_versaoReles;
    xSemaphoreGive(xMutexReles);

    if (xSemaphoreTake(xMutexDados, pdMS_TO_TICKS(30)) != pdTRUE) return;
    dadosAtuais = g_dados;
    xSemaphoreGive(xMutexDados);

    String horaAtual;
    bool horaValida = obterHoraAtual(horaAtual);

    for (int i = 0; i < 6; i++) {
        bool releLigado = estadoRelesAtual.status[i];
        ConfigRele& rCfg = cfg.reles[i];

        if (rCfg.modo == MODE_MANUAL) {
            releLigado = rCfg.estado_manual;
        } else if (rCfg.modo == MODE_SCHEDULE) {
            if (horaValida) {
                releLigado = horarioAtivo(rCfg.horario_liga, rCfg.horario_desliga, horaAtual);
            } else {
                releLigado = rCfg.estado_manual;
            }
        } else if (rCfg.modo == MODE_THERMOSTAT) {
            if (dadosAtuais.ds18b20Ok && numeroFinito(dadosAtuais.temperatura) && dadosAtuais.temperatura > -50.0f) {
                float t = dadosAtuais.temperatura;
                if (rCfg.tipo_termostato == 0) { // Aquecedor
                    if (t >= rCfg.temp_max) {
                        releLigado = false; // Excedeu limite máximo -> Desliga imediatamente!
                    } else if (t <= rCfg.temp_min) {
                        releLigado = true;  // Esfriou abaixo do mínimo -> Liga aquecedor!
                    }
                } else if (rCfg.tipo_termostato == 1) { // Resfriador / Ventoinha
                    if (t >= rCfg.temp_max) {
                        releLigado = true;  // Esquentou acima do máximo -> Liga ventoinha!
                    } else if (t <= rCfg.temp_min) {
                        releLigado = false; // Esfriou abaixo do mínimo -> Desliga ventoinha!
                    }
                }
            } else {
                // Sensor de temperatura ausente: não mantenha aquecedor/chiller energizado.
                releLigado = false;
            }
        } else if (rCfg.modo == MODE_CO2) {
            if (dadosAtuais.phValido && numeroFinito(dadosAtuais.ph) && dadosAtuais.ph >= 0.0f && dadosAtuais.ph <= 14.0f) {
                float ph = dadosAtuais.ph;
                bool dentroDoHorario = true;

                if (rCfg.co2_usa_agenda) {
                    dentroDoHorario = horaValida ? horarioAtivo(rCfg.horario_liga, rCfg.horario_desliga, horaAtual) : false;
                }

                if (ph <= rCfg.ph_min) {
                    // Água acidificou até o limite de segurança -> DESLIGA o CO2 imediatamente!
                    releLigado = false;
                } else if (ph >= rCfg.ph_max) {
                    // pH subiu -> Liga injeção de CO2 apenas se estiver no fotoperíodo permitido
                    releLigado = dentroDoHorario;
                } else if (!dentroDoHorario) {
                    // Fora do horário de injeção agendado -> Desliga CO2
                    releLigado = false;
                }
            } else {
                // TRAVA DE SEGURANÇA: Se o sensor de pH falhar/desconectar,
                // DESLIGA a solenoide de CO2 imediatamente para não asfixiar os peixes!
                releLigado = false;
            }
        }

        estadoRelesAtual.status[i] = releLigado;
    }

    // Commit condicional: uma alteração manual/remota durante o cálculo nunca
    // pode ser sobrescrita por este snapshot antigo.
    if (xSemaphoreTake(xMutexConfig, pdMS_TO_TICKS(15)) != pdTRUE) return;
    if (g_versaoConfig != versaoConfig) {
        xSemaphoreGive(xMutexConfig);
        return;
    }
    if (xSemaphoreTake(xMutexReles, pdMS_TO_TICKS(15)) != pdTRUE) {
        xSemaphoreGive(xMutexConfig);
        return;
    }
    if (g_versaoReles != versaoReles) {
        xSemaphoreGive(xMutexReles);
        xSemaphoreGive(xMutexConfig);
        return;
    }

    g_reles = estadoRelesAtual;
    g_versaoReles++;
    for (int i = 0; i < 6; i++) {
        digitalWrite(RELE_PINOS[i], estadoRelesAtual.status[i] ? RELE_LIGADO : RELE_DESLIGADO);
    }
    xSemaphoreGive(xMutexReles);
    xSemaphoreGive(xMutexConfig);
}

inline void processarLogicaReles() {
    processarLogicaTomadas();
}

#endif // TOMADAS_H
