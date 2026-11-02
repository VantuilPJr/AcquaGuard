# AcquaGuard

**Automação e monitoramento de aquários com ESP32 e interface web local.**

O projeto reúne controle de seis relés, leitura de temperatura, pH e corrente elétrica e regras de automação para equipamentos do aquário. A interface local permite acompanhar medições e configurar os dispositivos; a integração com Firebase oferece um caminho adicional de comunicação.

**Stack:** C++/Arduino · ESP32 · ESPAsyncWebServer · SPIFFS · ArduinoJson · Firebase REST

## O que foi implementado

- Controle manual e por horário dos relés.
- Modos de termostato e controle de CO₂ associado ao pH.
- Monitoramento de temperatura com DS18B20.
- Leitura e calibração de pH.
- Estimativas de corrente RMS, potência e consumo.
- Configuração persistida no ESP32, provisionamento de Wi-Fi e painel no navegador.
- Comunicação com Firebase e atualização de firmware pelos mecanismos presentes no projeto.

## Organização

| Arquivo | Responsabilidade |
| --- | --- |
| `AcquaGuard.ino` | Inicialização e execução do firmware |
| `Config.h` | Configuração compartilhada e persistência |
| `Tomadas.h` | Regras de acionamento dos equipamentos |
| `SensorTemperatura.h` / `SensorPH.h` | Aquisição e tratamento dos sensores |
| `SensoresEnergia.h` | Medições e estimativas elétricas |
| `WebServerManager.h` | Rotas e serviços da interface local |
| `WifiProvisionManager.h` | Provisionamento da conexão Wi-Fi |
| `FirebaseManager.h` | Comunicação com o serviço externo |
| `data/` | HTML, CSS e JavaScript do painel |

## Preparar o ambiente

1. Instale o suporte ao ESP32 no ambiente Arduino e abra `AcquaGuard.ino`.
2. Confira os pinos, sensores, relés e parâmetros definidos em `Config.h` para o seu hardware.
3. Instale as bibliotecas utilizadas nos `#include`, incluindo ArduinoJson, ESPAsyncWebServer e suas dependências, OneWire e DallasTemperature.
4. Crie `secrets.h` a partir de `secrets.example.h` e preencha somente suas próprias configurações. Não versione esse arquivo.
5. Prepare o filesystem SPIFFS com o conteúdo de `data/` usando uma ferramenta compatível com sua versão do ambiente ESP32.
6. Compile, envie o firmware e acompanhe o provisionamento e o endereço local pelo monitor serial.

O projeto não inclui um ambiente de compilação com versões de bibliotecas fixadas; compatibilidade do core ESP32, bibliotecas e ferramenta de upload deve ser conferida no seu ambiente.

## Estado e limites

O repositório contém firmware e interface de um projeto de hardware. Seu funcionamento depende da montagem, da calibração dos sensores e da configuração de rede. Estimativas elétricas não substituem instrumentos de medição certificados. As regras de proteção implementadas não são uma certificação de segurança elétrica.

Não há uma suíte automatizada de testes versionada neste repositório. Valide sensores e regras com uma montagem controlada antes de acionar equipamentos do aquário. Configurações de Firebase e credenciais pertencem ao responsável pela instalação.

## English summary

AcquaGuard is an ESP32 aquarium automation project with six relay channels, temperature and pH monitoring, current and power estimates, scheduled control and a local web dashboard. Its Arduino/C++ firmware also supports Firebase communication. Operation depends on hardware assembly, sensor calibration and environment setup; the repository does not claim certified electrical protection or laboratory-grade measurements.
