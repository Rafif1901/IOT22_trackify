#pragma once
#include <Arduino.h>

void initDisplayUI();
void DisplayTask(void * pvParameters);
void displayShowSleepScreen();
void displaySetBacklight(bool on);