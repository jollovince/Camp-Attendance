#line 1 "C:\\Users\\DELL\\OneDrive\\Desktop\\Camp_Attendace\\firmware\\esp32\\sd_config.h"
#pragma once

// microSD module on its own SPI bus (HSPI), separate from the TFT's VSPI bus.
// Wiring verified with firmware/tests/sd_test on 2026-11-21:
//   CS G13, SCK G14, MOSI G33, MISO G32, GND right-column GND, VCC Mega 5V.
// The card is best-effort: if it is missing or fails, cloud upload and the
// 20-event flash queue keep working, and the display shows an SD warning.
#ifndef CAMP_SD_BACKUP_ENABLED
#define CAMP_SD_BACKUP_ENABLED 1
#endif

constexpr int SD_BACKUP_CS = 13;
constexpr int SD_BACKUP_SCK = 14;
constexpr int SD_BACKUP_MISO = 32;
constexpr int SD_BACKUP_MOSI = 33;
