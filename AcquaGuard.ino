/*
 * ╔══════════════════════════════════════════════════════════════════╗
 * ║   AcquaGuard — Firmware ESP32 v5.0 (Produto Comercial)          ║
 * ║   Módulos: Config, Logger, Tomadas, Energia, pH, Temp, Historico ║
 * ║   Recursos: Provisionamento Wi-Fi AP + Captive Portal + OTA Local║
 * ╚══════════════════════════════════════════════════════════════════╝
 */

#include "Config.h"
#include "Logger.h"
#include "SensorTemperatura.h"
#include "SensorPH.h"
#include "SensoresEnergia.h"
#include "Tomadas.h"
#include "HistoricoData.h"
#include "WifiProvisionManager.h"
#include "WebServerManager.h"
#include "FirebaseManager.h"

// ═══════════════════════════════════════════════════════════════════
//  DEFINIÇÃO E INSTANCIAÇÃO DAS VARIÁVEIS GLOBAIS
// ═══════════════════════════════════════════════════════════════════
DadosSensores   g_dados;
ConfigSistema   g_config;
EstadoReles     g_reles;

SemaphoreHandle_t xMutexDados  = NULL;
SemaphoreHandle_t xMutexConfig = NULL;
SemaphoreHandle_t xMutexReles  = NULL;
SemaphoreHandle_t xMutexLog    = NULL;
SemaphoreHandle_t xMutexPrefs  = NULL;
SemaphoreHandle_t xMutexFs     = NULL;

volatile uint32_t g_versaoConfig = 0;
volatile uint32_t g_versaoReles  = 0;

volatile bool g_wifiConectado  = false;
volatile bool g_emModoAP       = false;
volatile unsigned long g_tUltimaAlteracaoLocal = 0;
volatile unsigned long g_tLedComandoAte = 0;
volatile bool g_erroSistema = false;
volatile uint32_t g_ultimaAcaoWebEpoch = 0;
volatile bool g_reinicioPendente = false;
volatile unsigned long g_tReinicioAgendado = 0;

Preferences     prefs;
AsyncWebServer  server(80);

OneWire           oneWire(PINO_DS18B20);
DallasTemperature tempSensor(&oneWire);

String g_logBuffer = "";

// ═══════════════════════════════════════════════════════════════════
//  TASK CORE 0 — REDE, SERVIDOR WEB E PROVISIONAMENTO WI-FI
// ═══════════════════════════════════════════════════════════════════
void TaskRede(void* pvParameters) {

    iniciarConexaoWifi();

    // No core ESP32 3.3, ArduinoOTA::setPassword() usa a pilha de rede.
    // Portanto ela só pode ser configurada depois de WiFi.mode()/WiFi.begin().
    ArduinoOTA.setHostname("AcquaGuard-ESP32");
    ArduinoOTA.setPassword(OTA_UPDATE_PASSWORD);
    ArduinoOTA.begin();

    initWebServer();

    if (g_wifiConectado) {
        // Descarta qualquer comando que tenha ficado pendente antes de um
        // reboot; o relé só aceita um novo comando remoto depois da conexão.
        g_tUltimaAlteracaoLocal = millis();
        initFirebase();
    }

    unsigned long tUltWifiCheck = 0;

    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(10));
        unsigned long agora = millis();

        if (g_reinicioPendente && (long)(agora - g_tReinicioAgendado) >= 0) {
            ESP.restart();
        }

        processarWifiManager();

        if (!g_emModoAP) {
            if (agora - tUltWifiCheck >= INTERVALO_WIFI_CHECK) {
                tUltWifiCheck = agora;
                g_wifiConectado = (WiFi.status() == WL_CONNECTED);
                if (!g_wifiConectado) WiFi.reconnect();
            }

            ArduinoOTA.handle();
            processarFirebase();
        }
    }
}

// ═══════════════════════════════════════════════════════════════════
//  TASK CORE 1 — SENSORES, ATUAÇÃO DE RELÉS E HISTÓRICO
// ═══════════════════════════════════════════════════════════════════
void TaskSensoresIO(void* pvParameters) {

    initTomadas();
    initSensorTemperatura();
    initSensorPH();
    initHistorico();

    unsigned long tUltHeartbeat    = 0;
    unsigned long tUltCorrente     = 0;
    unsigned long tUltPH           = 0;
    unsigned long tUltTempCiclo    = 0;
    unsigned long tTempRequisitado = 0;
    unsigned long tUltSalvaKwh     = 0;
    unsigned long tUltLedApBlink   = 0;
    bool          tempEmConversao  = false;
    bool          heartbeatState   = false;
    bool          ledApState       = false;

    for (;;) {
        unsigned long agora = millis();

        // 1. LED Heartbeat Verde (Funcionamento do Sistema)
        if (agora - tUltHeartbeat >= INTERVALO_HEARTBEAT) {
            tUltHeartbeat  = agora;
            heartbeatState = !heartbeatState;
            digitalWrite(LED_VERDE, heartbeatState ? HIGH : LOW);
        }

        // 2. LED Amarelo Status de Rede:
        // - Modo AP (Configuração): Pisca rápido (150ms)
        // - Modo STA Conectado: Aceso fixo
        // - Modo STA Desconectado: Apagado
        if (g_emModoAP) {
            if (agora - tUltLedApBlink >= 150) {
                tUltLedApBlink = agora;
                ledApState = !ledApState;
                digitalWrite(LED_AMARELO, ledApState ? HIGH : LOW);
            }
        } else {
            digitalWrite(LED_AMARELO, g_wifiConectado ? HIGH : LOW);
        }

        // LED vermelho: erro tem prioridade; sem erro, dá um flash curto a
        // cada comando local/remoto efetivamente aceito pelo controlador.
        if (g_erroSistema) {
            digitalWrite(LED_VERMELHO, HIGH);
        } else {
            bool pulsoComandoAtivo = (long)(g_tLedComandoAte - agora) > 0;
            digitalWrite(LED_VERMELHO, pulsoComandoAtivo ? HIGH : LOW);
        }

        // 3. Leitura de Temperatura (DS18B20 Não-Bloqueante)
        if (!tempEmConversao && (agora - tUltTempCiclo >= INTERVALO_TEMP)) {
            tempSensor.requestTemperatures();
            tTempRequisitado = agora;
            tempEmConversao  = true;
        }

        if (tempEmConversao && (agora - tTempRequisitado >= DS18B20_CONVERSAO_MS)) {
            float tempLida = tempSensor.getTempCByIndex(0);
            tUltTempCiclo   = agora;
            tempEmConversao = false;

            if (tempLida > -55.0f && tempLida < 125.0f && tempLida != 85.0f) {
                if (xSemaphoreTake(xMutexDados, pdMS_TO_TICKS(30)) == pdTRUE) {
                    g_dados.temperatura = tempLida;
                    g_dados.ds18b20Ok   = true;
                    xSemaphoreGive(xMutexDados);
                }
            } else {
                if (xSemaphoreTake(xMutexDados, pdMS_TO_TICKS(30)) == pdTRUE) {
                    g_dados.ds18b20Ok = false;
                    xSemaphoreGive(xMutexDados);
                }
            }
        }

        // 4. Leitura de pH (ADC1)
        if (agora - tUltPH >= INTERVALO_PH) {
            tUltPH = agora;
            processarLeituraPH();
        }

        // 5. Leitura de Corrente RMS e Potência (ACS712 True RMS)
        if (agora - tUltCorrente >= INTERVALO_CORRENTE) {
            tUltCorrente = agora;
            processarMedicaoEnergia();
        }

        // 6. Atuação dos Relés (Lógica dos Modos: Manual, Agenda, Termostato, CO2)
        processarLogicaReles();

        // 7. Persistência de kWh na NVS
        if (agora - tUltSalvaKwh >= INTERVALO_SALVA_KWH) {
            tUltSalvaKwh = agora;
            salvarKwhNvs();
        }

        // 8. Histórico em RAM e SPIFFS (a própria rotina controla os intervalos)
        processarHistorico();

        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

void setup() {
    Serial.begin(115200);

    pinMode(LED_AZUL, OUTPUT);
    pinMode(LED_VERMELHO, OUTPUT);
    pinMode(LED_VERDE, OUTPUT);
    pinMode(LED_AMARELO, OUTPUT);

    digitalWrite(LED_AZUL, LOW);
    digitalWrite(LED_VERMELHO, LOW);
    digitalWrite(LED_VERDE, LOW);
    digitalWrite(LED_AMARELO, LOW);

    // Falha segura já durante o boot, antes das tasks começarem.
    for (int i = 0; i < 6; i++) {
        pinMode(RELE_PINOS[i], OUTPUT);
        digitalWrite(RELE_PINOS[i], RELE_DESLIGADO);
    }

    xMutexDados  = xSemaphoreCreateMutex();
    xMutexConfig = xSemaphoreCreateMutex();
    xMutexReles  = xSemaphoreCreateMutex();
    xMutexLog    = xSemaphoreCreateMutex();
    xMutexPrefs  = xSemaphoreCreateMutex();
    xMutexFs     = xSemaphoreCreateMutex();

    if (xMutexDados == NULL || xMutexConfig == NULL || xMutexReles == NULL ||
        xMutexLog == NULL || xMutexPrefs == NULL || xMutexFs == NULL) {
        Serial.println("[FATAL] Não foi possível criar os mutexes do sistema.");
        while (true) vTaskDelay(pdMS_TO_TICKS(1000));
    }

    addLog("==================================================");
    addLog("   AcquaGuard v5.0 — Inicializando Sistema...     ");
    addLog("==================================================");

    carregarConfiguracoes();

    addLog("[Segurança] Usuário web/AP: admin | senha padrão configurada.");
    addLog("[Segurança] OTA local usa o usuário admin e a senha configurada para OTA.");

    BaseType_t taskRedeOk = xTaskCreatePinnedToCore(TaskRede, "TaskRede", 10240, NULL, 1, NULL, 0);
    BaseType_t taskIoOk   = xTaskCreatePinnedToCore(TaskSensoresIO, "TaskSensoresIO", 8192, NULL, 2, NULL, 1);
    if (taskRedeOk != pdPASS || taskIoOk != pdPASS) {
        Serial.println("[FATAL] Não foi possível criar as tasks do sistema.");
        for (int i = 0; i < 6; i++) digitalWrite(RELE_PINOS[i], RELE_DESLIGADO);
        while (true) vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

void loop() {
    vTaskDelete(NULL); // O loop principal é deletado; as tarefas sobram no FreeRTOS
}
