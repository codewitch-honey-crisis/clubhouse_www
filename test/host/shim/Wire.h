// Host stand-in: main.cpp includes <Wire.h> but doesn't use I2C on the PC
#pragma once
#include "Arduino.h"
class TwoWire {
public:
    void begin() {}
    void begin(int, int) {}
};
extern TwoWire Wire;
