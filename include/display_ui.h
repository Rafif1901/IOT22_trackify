#pragma once
#include <Arduino.h>

void initDisplayUI();
void DisplayTask(void * pvParameters);
void displayShowSleepScreen();
void displaySetBacklight(bool on);
void displaySetCover(const uint8_t *jpg, size_t len);
