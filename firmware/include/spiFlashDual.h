#ifndef SPIFLASHDUAL_ESP_H
#define SPIFLASHDUAL_ESP_H
/* "Flash externa" do MG21 = area do WAD na propria flash do ESP8266, lida com spi_flash_read e um buffer. */
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#define ESP_RB_SIZE 64
extern uint32_t esp_rb_addr;            /* endereco (offset no WAD) do 1o byte do buffer */
extern uint32_t esp_cur;                /* cursor atual */
extern uint8_t  esp_rb[ESP_RB_SIZE];
void esp_rb_fill(uint32_t addr);
uint32_t setSpiFlashAddressDualContinuousRead(uint32_t address);
void* spiFlashGetDataDual(void *dest, int len);
static inline void disableSpiFlashDualContinuousReadMode(void){}
static inline uint32_t setSpiFlashDualContinuousReadMode(uint32_t address){ return setSpiFlashAddressDualContinuousRead(address); }
static inline uint8_t spiFlashGetByteDual(void){
  uint32_t o = esp_cur - esp_rb_addr;
  if (o >= ESP_RB_SIZE) { esp_rb_fill(esp_cur); o = esp_cur - esp_rb_addr; }
  esp_cur++; return esp_rb[o];
}
static inline short spiFlashGetShortDual(void){ short s; spiFlashGetDataDual(&s, 2); return s; }
static inline int spiFlashGetSize(void){ return 0x2FB000; }
static inline void setSingleSPI(void){}
static inline void setDoubleSpiIn(void){}
static inline void spiFlashEraseSector(uint32_t a){(void)a;}
static inline void spiFlashProgramForDualRead(uint32_t a, uint8_t *b, int s){(void)a;(void)b;(void)s;}
#endif
