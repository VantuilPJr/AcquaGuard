#ifndef SENSOR_TEMPERATURA_H
#define SENSOR_TEMPERATURA_H

#include "Config.h"
#include <OneWire.h>
#include <DallasTemperature.h>

extern OneWire           oneWire;
extern DallasTemperature tempSensor;

inline void initSensorTemperatura() {
    tempSensor.begin();
    tempSensor.setWaitForConversion(false); // Conversão assíncrona não-bloqueante
}

#endif // SENSOR_TEMPERATURA_H
